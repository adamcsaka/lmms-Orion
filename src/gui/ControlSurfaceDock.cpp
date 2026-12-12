/*
 * ControlSurfaceDock.cpp - dockable live view of the shortcut controls
 *
 * This file is part of LMMS - https://lmms.io
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public
 * License as published by the Free Software Foundation; either
 * version 2 of the License, or (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * General Public License for more details.
 *
 * You should have received a copy of the GNU General Public
 * License along with this program (see COPYING); if not, write to the
 * Free Software Foundation, Inc., 51 Franklin Street, Fifth Floor,
 * Boston, MA 02110-1301 USA.
 *
 */

#include "ControlSurfaceDock.h"

#include <QAbstractButton>
#include <QApplication>
#include <QCheckBox>
#include <QDrag>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QMimeData>
#include <QMouseEvent>
#include <QPointer>
#include <QPushButton>
#include <QScrollArea>
#include <QShowEvent>
#include <QSignalBlocker>
#include <QSlider>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <functional>

#include "AutomatableModel.h"
#include "ConfigManager.h"
#include "ControlLayout.h"
#include "ControlShortcutDialog.h"
#include "ControlShortcuts.h"
#include "Fader.h"
#include "Knob.h"
#include "embed.h"

namespace lmms::gui
{

namespace
{

constexpr auto c_mimeType = "application/x-lmms-control-surface";


//! A plain slider wired to any AutomatableModel, including int and bool models.
class ModelSlider : public QSlider
{
public:
	explicit ModelSlider( AutomatableModel* model, QWidget* parent ) :
		QSlider( Qt::Horizontal, parent ),
		m_model( model )
	{
		setRange( 0, 1000 );
		updateFromModel();

		connect( this, &QSlider::valueChanged, this, [this]( int v ) {
			if ( !m_model ) { return; }
			const float min = m_model->minValue<float>();
			const float max = m_model->maxValue<float>();
			m_model->setValue( min + ( max - min ) * v / 1000.0f );
		} );
		connect( m_model, &AutomatableModel::dataChanged, this, [this]() {
			QSignalBlocker blocker( this );
			updateFromModel();
		} );
	}

private:
	void updateFromModel()
	{
		if ( !m_model ) { return; }
		const float min = m_model->minValue<float>();
		const float max = m_model->maxValue<float>();
		setValue( max > min
			? static_cast<int>( ( m_model->value<float>() - min ) / ( max - min ) * 1000.0f )
			: 0 );
	}

	QPointer<AutomatableModel> m_model;
};


//! Scroll content that keeps its flow layout's height in sync with its width.
class FlowContent : public QWidget
{
public:
	explicit FlowContent( QWidget* parent ) : QWidget( parent ) {}

protected:
	void resizeEvent( QResizeEvent* event ) override
	{
		QWidget::resizeEvent( event );
		// Setting the minimum height may trigger another resize; avoid a
		// recursive layout loop.
		if( m_inResize || width() <= 0 ) { return; }
		m_inResize = true;
		if( auto* l = layout() )
		{
			const int h = l->heightForWidth( width() );
			if( h != minimumHeight() ) { setMinimumHeight( h ); }
		}
		m_inResize = false;
	}

private:
	bool m_inResize = false;
};


//! One reorderable card. The drag handle starts a drag, the card itself is a
//! drop target. Uses callbacks instead of signals so no moc is needed here.
class ControlCard : public QFrame
{
public:
	explicit ControlCard( const QString& id, QWidget* parent ) :
		QFrame( parent ),
		m_id( id )
	{
		setFrameShape( QFrame::StyledPanel );
		setAcceptDrops( true );
	}

	void setHandle( QWidget* handle )
	{
		m_handle = handle;
		if( handle != nullptr ) { handle->installEventFilter( this ); }
	}

	void setDropHandler( std::function<void( const QString&, const QString& )> handler )
	{
		m_dropHandler = std::move( handler );
	}

	QString id() const { return m_id; }

protected:
	bool eventFilter( QObject* watched, QEvent* event ) override
	{
		if( watched == m_handle )
		{
			if( event->type() == QEvent::MouseButtonPress )
			{
				auto* me = static_cast<QMouseEvent*>( event );
				if( me->button() == Qt::LeftButton ) { m_dragStart = me->position().toPoint(); }
			}
			else if( event->type() == QEvent::MouseMove && !m_dragging )
			{
				auto* me = static_cast<QMouseEvent*>( event );
				if( ( me->buttons() & Qt::LeftButton )
					&& QApplication::activeModalWidget() == nullptr
					&& ( me->position().toPoint() - m_dragStart ).manhattanLength()
						>= QApplication::startDragDistance() )
				{
					m_dragging = true;
					QDrag drag( this );
					auto* mime = new QMimeData;
					mime->setData( c_mimeType, m_id.toUtf8() );
					drag.setMimeData( mime );
					drag.exec( Qt::MoveAction );
					m_dragging = false;
				}
			}
		}
		return QFrame::eventFilter( watched, event );
	}

	void dragEnterEvent( QDragEnterEvent* event ) override
	{
		if( event->mimeData()->hasFormat( c_mimeType ) ) { event->acceptProposedAction(); }
	}

	void dragMoveEvent( QDragMoveEvent* event ) override
	{
		if( event->mimeData()->hasFormat( c_mimeType ) ) { event->acceptProposedAction(); }
	}

	void dropEvent( QDropEvent* event ) override
	{
		if( !event->mimeData()->hasFormat( c_mimeType ) ) { return; }
		const QString draggedId = QString::fromUtf8( event->mimeData()->data( c_mimeType ) );
		if( draggedId != m_id && m_dropHandler ) { m_dropHandler( draggedId, m_id ); }
		event->acceptProposedAction();
	}

private:
	QString m_id;
	QPointer<QWidget> m_handle;
	QPoint m_dragStart;
	bool m_dragging = false;
	std::function<void( const QString&, const QString& )> m_dropHandler;
};


QString formatValue( float value )
{
	return QString::number( value, 'g', 4 );
}

} // namespace


ControlSurfaceDock::ControlSurfaceDock( QWidget* parent ) :
	QDockWidget( tr( "Control Surface" ), parent )
{
	setObjectName( QStringLiteral( "ControlSurfaceDock" ) );
	// Marks every child widget so the shortcut registry ignores the control
	// copies shown here (they are views, not real controls).
	setProperty( "lmms.controlSurface", true );
	setAllowedAreas( Qt::AllDockWidgetAreas );
	setFeatures( QDockWidget::DockWidgetMovable | QDockWidget::DockWidgetFloatable
		| QDockWidget::DockWidgetClosable );
	setWindowIcon( embed::getIconPixmap( "controller" ) );

	auto* content = new QWidget( this );
	auto* outer = new QVBoxLayout( content );
	outer->setContentsMargins( 2, 2, 2, 2 );
	outer->setSpacing( 2 );

	auto* topBar = new QHBoxLayout;
	m_showAllCheck = new QCheckBox( tr( "Show every registered control" ), content );
	m_showAllCheck->setToolTip( tr( "Also list controls that have no shortcut yet, so one can be assigned here" ) );
	topBar->addWidget( m_showAllCheck, 1 );
	auto* refreshBtn = new QPushButton( tr( "Refresh" ), content );
	refreshBtn->setToolTip( tr( "Rescan the controls of all open windows" ) );
	topBar->addWidget( refreshBtn );
	outer->addLayout( topBar );

	auto* scroll = new QScrollArea( content );
	scroll->setWidgetResizable( true );
	scroll->setFrameShape( QFrame::NoFrame );
	m_rowsWidget = new FlowContent( scroll );
	m_flow = new ControlLayout( m_rowsWidget );
	scroll->setWidget( m_rowsWidget );
	outer->addWidget( scroll, 1 );

	setWidget( content );

	loadSettings();

	connect( m_showAllCheck, &QCheckBox::toggled, this, [this]( bool checked ) {
		ConfigManager::inst()->setValue( "ui", "controlsurfaceshowall",
			checked ? QStringLiteral( "1" ) : QStringLiteral( "0" ) );
		rebuild();
	} );
	connect( refreshBtn, &QPushButton::clicked, this, &ControlSurfaceDock::rebuild );
}


void ControlSurfaceDock::loadSettings()
{
	auto* config = ConfigManager::inst();
	m_order = config->value( "ui", "controlsurfaceorder" )
		.split( QLatin1Char( '\t' ), Qt::SkipEmptyParts );

	const QSignalBlocker blocker( m_showAllCheck );
	m_showAllCheck->setChecked(
		config->value( "ui", "controlsurfaceshowall", "0" ).toInt() != 0 );
}


void ControlSurfaceDock::saveOrder() const
{
	ConfigManager::inst()->setValue( "ui", "controlsurfaceorder",
		m_order.join( QLatin1Char( '\t' ) ) );
}


void ControlSurfaceDock::showEvent( QShowEvent* event )
{
	QDockWidget::showEvent( event );
	// Populate after the dock is on screen: creating every control widget can
	// take a moment and should not delay the window itself.
	QMetaObject::invokeMethod( this, &ControlSurfaceDock::rebuild, Qt::QueuedConnection );
}


QStringList ControlSurfaceDock::orderedTargetIds() const
{
	QStringList available;
	for( const auto& target : controlShortcuts()->registeredTargets() )
	{
		available << target.id;
	}

	QStringList order;
	for( const QString& id : m_order )
	{
		if( available.contains( id ) && !order.contains( id ) ) { order << id; }
	}
	for( const QString& id : available )
	{
		if( !order.contains( id ) ) { order << id; }
	}
	return order;
}


void ControlSurfaceDock::reorder( const QString& draggedId, const QString& targetId )
{
	if( draggedId == targetId ) { return; }

	QStringList order = orderedTargetIds();
	const int from = order.indexOf( draggedId );
	if( from < 0 ) { return; }
	order.removeAt( from );
	int to = order.indexOf( targetId );
	if( to < 0 ) { to = order.size(); }
	order.insert( to, draggedId );

	m_order = order;
	saveOrder();
	// Defer the rebuild: the drop happens inside the dragged card's event
	// handler, which is deleted by the rebuild.
	QMetaObject::invokeMethod( this, &ControlSurfaceDock::rebuild, Qt::QueuedConnection );
}


void ControlSurfaceDock::rebuild()
{
	if( m_rebuilding || m_flow == nullptr ) { return; }
	m_rebuilding = true;

	while( QLayoutItem* item = m_flow->takeAt( 0 ) )
	{
		if( QWidget* w = item->widget() )
		{
			w->hide();
			w->deleteLater();
		}
		delete item;
	}

	auto targets = controlShortcuts()->registeredTargets();
	std::sort( targets.begin(), targets.end(),
		[]( const auto& a, const auto& b ) { return a.label.localeAwareCompare( b.label ) < 0; } );

	QHash<QString, ControlShortcuts::TargetInfo> byId;
	for( const auto& target : targets ) { byId.insert( target.id, target ); }

	const QStringList order = orderedTargetIds();
	int orderIndex = 0;

	for( const QString& id : order )
	{
		const auto target = byId.value( id );
		if( target.widget == nullptr ) { continue; }

		ControlShortcuts::Binding binding;
		const bool bound = controlShortcuts()->bindingFor( target.widget, &binding );
		if( !m_showAllCheck->isChecked() && !bound ) { continue; }

		AutomatableModel* model = controlShortcuts()->modelFor( target.widget );

		auto* card = new ControlCard( id, m_rowsWidget );
		card->setObjectName( QStringLiteral( "%1|%2|%3" )
			.arg( orderIndex++, 6, 10, QLatin1Char( '0' ) )
			.arg( target.label, id ) );

		auto* cardLayout = new QVBoxLayout( card );
		cardLayout->setContentsMargins( 4, 2, 4, 2 );
		cardLayout->setSpacing( 2 );

		auto* header = new QHBoxLayout;
		auto* handle = new QLabel( QStringLiteral( "☰" ), card );
		handle->setToolTip( tr( "Drag to rearrange" ) );
		handle->setCursor( Qt::OpenHandCursor );
		header->addWidget( handle );
		auto* nameLabel = new QLabel( target.label, card );
		nameLabel->setToolTip( target.widget->toolTip().isEmpty()
			? target.label : target.widget->toolTip() );
		header->addWidget( nameLabel, 1 );
		auto* assignBtn = new QToolButton( card );
		assignBtn->setAutoRaise( true );
		assignBtn->setIcon( embed::getIconPixmap( "keyboard" ) );
		assignBtn->setToolTip( binding.keySequence.isEmpty()
			? tr( "Assign a keyboard shortcut" )
			: tr( "Edit the keyboard shortcut (%1)" ).arg( binding.keySequence ) );
		const QPointer<QWidget> source = target.widget;
		connect( assignBtn, &QToolButton::clicked, this, [this, source]() {
			if( source == nullptr ) { return; }
			ControlShortcutDialog dlg( source, this );
			dlg.exec();
			rebuild();
		} );
		header->addWidget( assignBtn );
		cardLayout->addLayout( header );

		auto* row = new QHBoxLayout;
		if( auto* knobSource = dynamic_cast<Knob*>( target.widget );
			knobSource != nullptr && dynamic_cast<FloatModel*>( model ) != nullptr )
		{
			auto* knob = new Knob( knobSource->knobNum(), card );
			knob->setModel( static_cast<FloatModel*>( model ) );
			row->addWidget( knob );
		}
		else if( auto* faderSource = dynamic_cast<Fader*>( target.widget );
			faderSource != nullptr && dynamic_cast<FloatModel*>( model ) != nullptr )
		{
			Q_UNUSED( faderSource )
			auto* fader = new Fader( static_cast<FloatModel*>( model ),
				target.label, card );
			fader->setFixedSize( 23, 116 );
			row->addWidget( fader );
		}
		else if( auto* buttonSource = qobject_cast<QAbstractButton*>( target.widget ) )
		{
			auto* button = new QPushButton( buttonSource->text().isEmpty()
				? tr( "Press" ) : buttonSource->text(), card );
			button->setCheckable( buttonSource->isCheckable() );
			if( model != nullptr )
			{
				button->setChecked( model->value<float>() > ( model->minValue<float>() + model->maxValue<float>() ) / 2 );
				connect( button, &QPushButton::clicked, model, [model, button]() {
					model->setValue( button->isChecked()
						? model->maxValue<float>() : model->minValue<float>() );
				} );
				connect( model, &AutomatableModel::dataChanged, button, [model, button]() {
					const QSignalBlocker blocker( button );
					button->setChecked( model->value<float>()
						> ( model->minValue<float>() + model->maxValue<float>() ) / 2 );
				} );
			}
			else
			{
				connect( button, &QPushButton::clicked, target.widget,
					[buttonSource]() { buttonSource->click(); } );
			}
			row->addWidget( button, 1 );
		}
		else if( model != nullptr )
		{
			row->addWidget( new ModelSlider( model, card ), 1 );
		}
		cardLayout->addLayout( row );

		if( model != nullptr )
		{
			auto* valueLabel = new QLabel( formatValue( model->value<float>() ), card );
			valueLabel->setMinimumWidth( 50 );
			auto updateValue = [valueLabel, model]() {
				valueLabel->setText( formatValue( model->value<float>() ) );
			};
			connect( model, &AutomatableModel::dataChanged, valueLabel, updateValue );
			row->addWidget( valueLabel );
		}
		else if( !binding.keySequence.isEmpty() )
		{
			auto* keyLabel = new QLabel( binding.keySequence, card );
			keyLabel->setStyleSheet( QStringLiteral( "font-weight: bold;" ) );
			cardLayout->addWidget( keyLabel );
		}

		card->setHandle( handle );
		card->setDropHandler( [this]( const QString& dragged, const QString& droppedOn ) {
			reorder( dragged, droppedOn );
		} );
		m_flow->addWidget( card );
	}

	m_rebuilding = false;
	m_flow->invalidate();
	const int requiredHeight = m_flow->heightForWidth( m_rowsWidget->width() );
	if( requiredHeight != m_rowsWidget->minimumHeight() )
	{
		m_rowsWidget->setMinimumHeight( requiredHeight );
	}
	m_rowsWidget->updateGeometry();
}

} // namespace lmms::gui

/*
 * EffectView.cpp - view-component for an effect
 *
 * Copyright (c) 2006-2007 Danny McRae <khjklujn/at/users.sourceforge.net>
 * Copyright (c) 2007-2014 Tobias Doerffel <tobydox/at/users.sourceforge.net>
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

#include <QLayout>
#include <QMouseEvent>
#include <QKeyEvent>
#include <QPushButton>
#include <QPainter>
#include <QTimer>
#include <QApplication>
#include <QClipboard>
#include <QMimeData>
#include <QDomDocument>

#include "EffectView.h"
#include "EffectControls.h"
#include "EffectRackView.h"
#include "DummyEffect.h"
#include "CaptionMenu.h"
#include "embed.h"
#include "GuiApplication.h"
#include "FontHelper.h"
#include "Knob.h"
#include "LedCheckBox.h"
#include "MainWindow.h"
#include "SubWindow.h"
#include "TempoSyncKnob.h"


namespace lmms::gui
{

EffectView::EffectView( Effect * _model, QWidget * _parent ) :
	PluginView( _model, _parent ),
	m_bg( embed::getIconPixmap( "effect_plugin" ) ),
	m_subWindow( nullptr ),
	m_controlView(nullptr),
	m_dragging(false)
{
	setFixedSize(EffectView::DEFAULT_WIDTH, EffectView::DEFAULT_HEIGHT);
	setFocusPolicy(Qt::StrongFocus);

	// Disable effects that are of type "DummyEffect"
	bool isEnabled = !dynamic_cast<DummyEffect *>( effect() );
	m_bypass = new LedCheckBox( this, "", isEnabled ? LedCheckBox::LedColor::Green : LedCheckBox::LedColor::Red );
	m_bypass->move( 3, 3 );
	m_bypass->setEnabled( isEnabled );
	m_bypass->setToolTip(tr("On/Off"));

	connect(getGUI()->mainWindow(), &MainWindow::periodicUpdate, this, &EffectView::corruptStateUpdate);

	m_wetDry = new Knob(KnobType::Bright26, tr("W/D"), this, Knob::LabelRendering::LegacyFixedFontSize);
	m_wetDry->move( 40 - m_wetDry->width() / 2, 5 );
	m_wetDry->setEnabled( isEnabled );
	m_wetDry->setHintText( tr( "Wet Level:" ), "" );


	m_autoQuit = new TempoSyncKnob(KnobType::Bright26, tr("DECAY"), this, Knob::LabelRendering::LegacyFixedFontSize);
	m_autoQuit->move( 78 - m_autoQuit->width() / 2, 5 );
	m_autoQuit->setEnabled(isEnabled && effect()->autoQuitEnabled());
	m_autoQuit->setHintText( tr( "Time:" ), "ms" );

	setModel( _model );

	if( effect()->controls()->controlCount() > 0 )
	{
		auto ctls_btn = new QPushButton(tr("Controls"), this);
		QFont f = ctls_btn->font();
		ctls_btn->setFont(adjustedToPixelSize(f, DEFAULT_FONT_SIZE));
		ctls_btn->setGeometry( 150, 14, 50, 20 );
		ctls_btn->setFocusPolicy(Qt::NoFocus);
		connect( ctls_btn, SIGNAL(clicked()),
					this, SLOT(editControls()));

		m_controlView = effect()->controls()->createView();
		if (m_controlView)
		{
			m_subWindow = getGUI()->mainWindow()->addWindowedWidget(m_controlView);
			m_subWindow->setWindowFlag(Qt::WindowMaximizeButtonHint, false);
			m_subWindow->hide();
		}
	}

	// Note: a QGraphicsOpacityEffect used to be installed permanently on every
	// effect view. Qt renders a widget with a graphics effect through an
	// offscreen pixmap and repaints/composites it on every update, which made
	// racks with several effects noticeably sluggish. Drag feedback is now
	// drawn without a per-widget graphics effect.

	//move above vst effect view creation
	//setModel( _model );
}




EffectView::~EffectView()
{
	delete m_subWindow;
}




void EffectView::editControls()
{
	if( m_subWindow )
	{
		if (!m_controlView->isVisible())
		{
			m_subWindow->show();
			m_subWindow->raise();
			effect()->controls()->setViewVisible(true); // TODO is this even needed?
		}
		else
		{
			m_subWindow->hide();
			effect()->controls()->setViewVisible( false );
		}
	}
}




void EffectView::moveUp()
{
	emit movedUp(this);
}




void EffectView::moveDown()
{
	emit movedDown(this);
}



void EffectView::deletePlugin()
{
	emit deletedPlugin(this);
}




void EffectView::contextMenuEvent( QContextMenuEvent * )
{
	QPointer<CaptionMenu> contextMenu = new CaptionMenu( model()->displayName(), this );
	contextMenu->addAction( embed::getIconPixmap( "arp_up" ),
						tr( "Move &up" ),
						this, SLOT(moveUp()));
	contextMenu->addAction( embed::getIconPixmap( "arp_down" ),
						tr( "Move &down" ),
						this, SLOT(moveDown()));
	contextMenu->addSeparator();
	contextMenu->addAction( embed::getIconPixmap( "edit_copy" ),
						tr( "&Copy effect" ),
						this, SLOT(copyEffect()), QKeySequence::Copy);
	contextMenu->addAction( embed::getIconPixmap( "edit_paste" ),
						tr( "&Paste effect" ),
						this, SLOT(pasteEffect()), QKeySequence::Paste);
	contextMenu->addAction( embed::getIconPixmap( "cancel" ),
						tr( "&Delete effect" ),
						this, SLOT(deletePlugin()), QKeySequence::Delete);
	contextMenu->addSeparator();
	contextMenu->addAction( embed::getIconPixmap( "cancel" ),
						tr( "&Remove this plugin" ),
						this, SLOT(deletePlugin()));
	contextMenu->addSeparator();
	contextMenu->addAction( embed::getIconPixmap( "edit_undo" ),
						tr( "&Reset effect settings" ),
						this, SLOT(resetEffectSettings()));

	// Which stereo side the effect is applied to.
	auto* sideMenu = contextMenu->addMenu( tr( "Apply effect to" ) );
	const auto addSideAction = [this, sideMenu]( const QString& text, Effect::ChannelMode mode ) {
		auto* action = sideMenu->addAction( text );
		action->setCheckable( true );
		action->setChecked( effect()->m_channelModeModel.value() == static_cast<int>( mode ) );
		connect( action, &QAction::triggered, this, [this, mode] {
			effect()->m_channelModeModel.setValue( static_cast<int>( mode ) );
		} );
	};
	addSideAction( tr( "Both sides" ), Effect::ChannelMode::Both );
	addSideAction( tr( "Left side only" ), Effect::ChannelMode::Left );
	addSideAction( tr( "Right side only" ), Effect::ChannelMode::Right );

	contextMenu->addSeparator();
	contextMenu->exec( QCursor::pos() );
	delete contextMenu;
}

void EffectView::resetEffectSettings()
{
	Effect* e = effect();
	if( e == nullptr || e->controls() == nullptr )
	{
		return;
	}

	e->controls()->addJournalCheckPoint();
	for( auto* model : e->controls()->findChildren<AutomatableModel*>() )
	{
		if( model != nullptr )
		{
			model->reset();
		}
	}
}




void EffectView::copyEffect()
{
	if (!effect() || !effect()->descriptor()) { return; }
	QDomDocument doc;
	QDomElement root = doc.createElement( "lmms_clipboard_effects" );
	doc.appendChild( root );
	QDomElement ef = effect()->saveState( doc, root );
	ef.setAttribute( "name", QString::fromUtf8( effect()->descriptor()->name ) );
	ef.appendChild( effect()->key().saveXML( doc ) );

	auto clipboard = QApplication::clipboard();
	auto mimeData = new QMimeData();
	mimeData->setData( "application/x-lmms-effect", doc.toByteArray() );
	mimeData->setText( doc.toString() );
	clipboard->setMimeData( mimeData );
}

void EffectView::pasteEffect()
{
	emit pasteEffectRequested();
}

void EffectView::keyPressEvent( QKeyEvent * _ke )
{
	if (_ke->matches( QKeySequence::Copy ))
	{
		copyEffect();
		_ke->accept();
		return;
	}
	else if (_ke->matches( QKeySequence::Paste ))
	{
		pasteEffect();
		_ke->accept();
		return;
	}
	else if (_ke->matches( QKeySequence::Delete ))
	{
		deletePlugin();
		_ke->accept();
		return;
	}
	PluginView::keyPressEvent( _ke );
}



void EffectView::highlight()
{
	m_highlighted = true;
	update();
	QTimer::singleShot(1400, this, [this]() {
		if (m_highlighted)
		{
			m_highlighted = false;
			update();
		}
	});
}

void EffectView::mousePressEvent(QMouseEvent* event)
{
	if (event->button() == Qt::LeftButton)
	{
		m_dragging = true;
		QCursor c(Qt::SizeVerCursor);
		QApplication::setOverrideCursor(c);
		update();
	}
}

void EffectView::mouseReleaseEvent(QMouseEvent* event)
{
	if (event->button() == Qt::LeftButton)
	{
		m_dragging = false;
		QApplication::restoreOverrideCursor();
		update();
	}
}

void EffectView::mouseMoveEvent(QMouseEvent* event)
{
	if (!m_dragging) { return; }
	if (event->pos().y() < 0)
	{
		moveUp();
	}
	else if (event->pos().y() > EffectView::DEFAULT_HEIGHT)
	{
		moveDown();
	}
}



void EffectView::paintEvent( QPaintEvent * )
{
	QPainter p( this );
	p.drawPixmap( 0, 0, m_bg );

	QFont f = adjustedToPixelSize(font(), DEFAULT_FONT_SIZE);
	f.setBold( true );
	p.setFont( f );

	QString elidedText = p.fontMetrics().elidedText( model()->displayName(), Qt::ElideRight, width() - 22 );

	p.setPen( palette().shadow().color() );
	p.drawText( 6, 55, elidedText );
	p.setPen( palette().text().color() );
	p.drawText( 5, 54, elidedText );

	// Stereo-side indicator: a small coloured arrow pointing to the side the
	// effect is restricted to. Both sides draws nothing.
	const int side = effect()->m_channelModeModel.value();
	if( side != 0 )
	{
		const bool left = side == 1;
		const QPointF center( width() - 14.0, 13.0 );
		QPolygonF arrow;
		if( left )
		{
			arrow << QPointF( center.x() + 6, center.y() - 6 )
				<< QPointF( center.x() + 6, center.y() + 6 )
				<< QPointF( center.x() - 6, center.y() );
		}
		else
		{
			arrow << QPointF( center.x() - 6, center.y() - 6 )
				<< QPointF( center.x() - 6, center.y() + 6 )
				<< QPointF( center.x() + 6, center.y() );
		}
		p.setRenderHint( QPainter::Antialiasing );
		p.setPen( QPen( Qt::black, 1 ) );
		p.setBrush( left ? QColor( 255, 60, 60 ) : QColor( 255, 70, 200 ) );
		p.drawPolygon( arrow );
	}

	// Lightweight drag feedback (replaces the old always-on
	// QGraphicsOpacityEffect which forced offscreen compositing).
	if (m_dragging)
	{
		p.fillRect(rect(), QColor(0, 0, 0, 70));
	}

	if (m_highlighted)
	{
		p.fillRect(rect(), QColor(255, 220, 120, 60));
		p.setPen(QPen(QColor(255, 200, 60), 3));
		p.setBrush(Qt::NoBrush);
		p.drawRect(rect().adjusted(1, 1, -2, -2));
	}
}




void EffectView::modelChanged()
{
	m_bypass->setModel( &effect()->m_enabledModel );
	m_wetDry->setModel( &effect()->m_wetDryModel );
	m_autoQuit->setModel( &effect()->m_autoQuitModel );
}

void EffectView::corruptStateUpdate()
{
	if (dynamic_cast<DummyEffect*>(effect())) { return; }

	const int corrupted = effect()->isCorrupted() ? 1 : 0;
	if (corrupted == m_lastCorruptState) { return; }
	m_lastCorruptState = corrupted;

	if (corrupted)
	{
		m_bypass->setLedColor(LedCheckBox::LedColor::Red);
		m_bypass->setToolTip(tr("Corrupted audio detected: muting affected channels"));
	}
	else
	{
		m_bypass->setLedColor(LedCheckBox::LedColor::Green);
		m_bypass->setToolTip(tr("On/Off"));
	}
}

} // namespace lmms::gui

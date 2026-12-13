/*
 * ControlShortcutDialog.cpp - editor for per-control keyboard shortcuts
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
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public
 * License along with this program (see COPYING); if not, write to the
 * Free Software Foundation, Inc., 51 Franklin Street, Fifth Floor,
 * Boston, MA 02110-1301 USA.
 *
 */

#include "ControlShortcutDialog.h"

#include <QAbstractButton>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QKeySequenceEdit>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QScrollArea>
#include <QSpinBox>
#include <QVBoxLayout>

#include "AppShortcuts.h"
#include "AutomatableModel.h"
#include "ControlShortcuts.h"
#include "embed.h"


namespace lmms::gui
{


ControlShortcutDialog::ControlShortcutDialog( QWidget* target, QWidget* parent ) :
	QDialog( parent )
{
	QString label;
	float minV = 0.0f;
	float maxV = 0.0f;

	QString id;
	ControlShortcuts::Binding existing;
	const ControlShortcuts::Binding* existingPtr = nullptr;
	bool activatesWidget = false;

	if( target != nullptr )
	{
		id = controlShortcuts()->targetIdFor( target );
		m_targetWidget = target;
		if( AutomatableModel* model = controlShortcuts()->modelFor( target ) )
		{
			label = model->displayName();
			minV = model->minValue<float>();
			maxV = model->maxValue<float>();
		}
		else
		{
			activatesWidget = ControlShortcuts::isActivatable( target );
			if( auto* button = qobject_cast<QAbstractButton*>( target ) )
			{
				label = button->text();
				if( label.isEmpty() ) { label = button->toolTip(); }
			}
		}
		if( controlShortcuts()->bindingFor( target, &existing ) )
		{
			existingPtr = &existing;
			activatesWidget = activatesWidget || existing.activatesWidget;
			if( label.isEmpty() ) { label = existing.label; }
			if( minV == maxV && !existing.values.isEmpty() )
			{
				minV = existing.minValue;
				maxV = existing.maxValue;
			}
		}
	}

	init( id, label, minV, maxV, existingPtr, activatesWidget );
}


ControlShortcutDialog::ControlShortcutDialog( const QString& targetId, QWidget* parent ) :
	QDialog( parent )
{
	ControlShortcuts::Binding existing;
	const ControlShortcuts::Binding* existingPtr = nullptr;
	QString label;
	float minV = 0.0f;
	float maxV = 0.0f;
	bool activatesWidget = false;

	if( controlShortcuts()->bindingForId( targetId, &existing ) )
	{
		existingPtr = &existing;
		label = existing.label;
		minV = existing.minValue;
		maxV = existing.maxValue;
		activatesWidget = existing.activatesWidget;
	}
	else
	{
		label = targetId.section( QLatin1Char( '/' ), -1 );
		QWidget* w = controlShortcuts()->widgetForId( targetId );
		activatesWidget = w != nullptr && controlShortcuts()->modelFor( w ) == nullptr
			&& ControlShortcuts::isActivatable( w );
	}

	init( targetId, label, minV, maxV, existingPtr, activatesWidget );
}


void ControlShortcutDialog::init( const QString& targetId, const QString& label,
	float minValue, float maxValue, const ControlShortcuts::Binding* existing,
	bool activatesWidget )
{
	m_targetId = targetId;
	m_label = label;
	m_minValue = minValue;
	m_maxValue = maxValue;
	m_hadExisting = existing != nullptr;
	m_activatesWidget = activatesWidget;

	setWindowTitle( tr( "Keyboard shortcut" ) );
	setWindowIcon( embed::getIconPixmap( "colorize" ) );
	setMinimumWidth( 420 );

	auto* mainLayout = new QVBoxLayout( this );

	auto* infoLabel = new QLabel(
		tr( "Control: %1" ).arg( label.isEmpty() ? m_targetId : label ), this );
	infoLabel->setStyleSheet( QStringLiteral( "font-weight: bold;" ) );
	mainLayout->addWidget( infoLabel );

	auto* form = new QFormLayout;

	m_keyEdit = new QKeySequenceEdit( this );
	if( existing != nullptr )
	{
		m_keyEdit->setKeySequence( QKeySequence( existing->keySequence ) );
	}
	form->addRow( tr( "Shortcut key:" ), m_keyEdit );

	mainLayout->addLayout( form );

	if( m_activatesWidget )
	{
		auto* hint = new QLabel(
			tr( "This control has no value range. The shortcut will press the button." ), this );
		hint->setWordWrap( true );
		mainLayout->addWidget( hint, 1 );
	}
	else
	{
		m_stepsSpin = new QSpinBox( this );
		m_stepsSpin->setRange( 1, 32 );
		m_stepsSpin->setValue( existing != nullptr ? qMax( 1, existing->values.size() ) : 2 );
		connect( m_stepsSpin, QOverload<int>::of( &QSpinBox::valueChanged ),
			this, &ControlShortcutDialog::onStepsChanged );
		form->addRow( tr( "Steps:" ), m_stepsSpin );

		m_modeCombo = new QComboBox( this );
		m_modeCombo->addItem( tr( "Sequential (in order, wraps around)" ),
			static_cast<int>( ControlShortcuts::StepMode::Sequential ) );
		m_modeCombo->addItem( tr( "Random (random value each press)" ),
			static_cast<int>( ControlShortcuts::StepMode::Random ) );
		m_modeCombo->addItem( tr( "Reverse (last to first, wraps around)" ),
			static_cast<int>( ControlShortcuts::StepMode::Reverse ) );
		if( existing != nullptr )
		{
			m_modeCombo->setCurrentIndex( m_modeCombo->findData(
				static_cast<int>( existing->mode ) ) );
		}
		form->addRow( tr( "Step order:" ), m_modeCombo );

		auto* stepsGroup = new QGroupBox( tr( "Step values (pressed %1 times = one full cycle)" )
			.arg( m_stepsSpin->value() ), this );
		auto* stepsLayout = new QVBoxLayout( stepsGroup );
		m_stepsContainer = stepsGroup;
		m_stepsLayout = stepsLayout;

		auto* scroll = new QScrollArea( this );
		scroll->setWidget( stepsGroup );
		scroll->setWidgetResizable( true );
		scroll->setFrameShape( QFrame::NoFrame );
		scroll->setMaximumHeight( 220 );
		mainLayout->addWidget( scroll, 1 );

		auto* fillBtn = new QPushButton( tr( "Fill evenly from min to max" ), this );
		fillBtn->setToolTip( tr( "Distribute the middle step values evenly between the first and last step values" ) );
		connect( fillBtn, &QPushButton::clicked, this, &ControlShortcutDialog::onFillEvenly );
		mainLayout->addWidget( fillBtn );
	}

	auto* buttons = new QDialogButtonBox( QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this );
	if( m_hadExisting )
	{
		auto* removeBtn = buttons->addButton( tr( "Remove shortcut" ), QDialogButtonBox::DestructiveRole );
		connect( removeBtn, &QPushButton::clicked, this, &ControlShortcutDialog::onRemove );
	}
	connect( buttons, &QDialogButtonBox::accepted, this, &ControlShortcutDialog::accept );
	connect( buttons, &QDialogButtonBox::rejected, this, &QDialog::reject );
	mainLayout->addWidget( buttons );

	rebuildValueRows();
}


void ControlShortcutDialog::rebuildValueRows()
{
	if( m_activatesWidget || m_stepsLayout == nullptr ) { return; }

	// clear old rows
	while( QLayoutItem* item = m_stepsLayout->takeAt( 0 ) )
	{
		if( QWidget* w = item->widget() ) { w->deleteLater(); }
		delete item;
	}
	m_valueSpins.clear();

	const int count = m_stepsSpin->value();
	const int decimals = ( m_maxValue - m_minValue ) < 2.0f ? 4 : 3;

	ControlShortcuts::Binding existing;
	const bool hasExisting = m_targetWidget != nullptr
		? controlShortcuts()->bindingFor( m_targetWidget, &existing )
		: controlShortcuts()->bindingForId( m_targetId, &existing );

	for( int i = 0; i < count; ++i )
	{
		auto* row = new QWidget( m_stepsContainer );
		auto* rowLayout = new QHBoxLayout( row );
		rowLayout->setContentsMargins( 0, 0, 0, 0 );
		rowLayout->addWidget( new QLabel( tr( "Step %1:" ).arg( i + 1 ), row ) );

		auto* spin = new QDoubleSpinBox( row );
		spin->setRange( m_minValue, m_maxValue );
		spin->setDecimals( decimals );
		spin->setSingleStep( ( m_maxValue - m_minValue ) / 100.0 );
		spin->setKeyboardTracking( false );

		float value = m_minValue;
		if( hasExisting && i < existing.values.size() )
		{
			value = existing.values[i];
		}
		else if( count > 1 )
		{
			value = m_minValue + ( m_maxValue - m_minValue ) * i / ( count - 1 );
		}
		spin->setValue( value );

		rowLayout->addWidget( spin, 1 );
		m_stepsLayout->addWidget( row );
		m_valueSpins << spin;
	}
}


void ControlShortcutDialog::onStepsChanged( int count )
{
	Q_UNUSED( count )
	rebuildValueRows();
	m_stepsContainer->setTitle( tr( "Step values (pressed %1 times = one full cycle)" )
		.arg( m_stepsSpin->value() ) );
}


void ControlShortcutDialog::onFillEvenly()
{
	const int count = m_valueSpins.size();
	if( count == 0 ) { return; }

	// Keep the values the user set for the first and last step and only
	// distribute the steps in between: 0 ... 100 with 4 steps becomes
	// 0, 33.33, 66.66, 100 instead of overwriting the endpoints.
	const float first = static_cast<float>( m_valueSpins.first()->value() );
	const float last = static_cast<float>( m_valueSpins.last()->value() );
	for( int i = 0; i < count; ++i )
	{
		const float v = count > 1
			? first + ( last - first ) * i / ( count - 1 )
			: first;
		m_valueSpins[i]->setValue( v );
	}
}


void ControlShortcutDialog::onRemove()
{
	if( m_targetWidget != nullptr )
	{
		controlShortcuts()->removeBinding( m_targetWidget );
	}
	else
	{
		controlShortcuts()->removeBindingForId( m_targetId );
	}
	done( QDialog::Accepted );
}


void ControlShortcutDialog::accept()
{
	const QString key = m_keyEdit->keySequence().toString();
	if( key.isEmpty() )
	{
		if( m_targetWidget != nullptr )
		{
			controlShortcuts()->removeBinding( m_targetWidget );
		}
		else
		{
			controlShortcuts()->removeBindingForId( m_targetId );
		}
		done( QDialog::Accepted );
		return;
	}

	QVector<float> values;
	for( auto* spin : m_valueSpins )
	{
		values << static_cast<float>( spin->value() );
	}

	const auto mode = m_modeCombo != nullptr
		? static_cast<ControlShortcuts::StepMode>( m_modeCombo->currentData().toInt() )
		: ControlShortcuts::StepMode::Sequential;

	const auto tryAssign = [this, &key, &values, mode]() {
		return m_targetWidget != nullptr
			? controlShortcuts()->setBinding( m_targetWidget, key, values, mode )
			: controlShortcuts()->setBindingForId( m_targetId, m_label,
				m_minValue, m_maxValue, key, values, mode, m_activatesWidget );
	};

	bool ok = tryAssign();
	if( !ok )
	{
		const QString exceptId = m_targetWidget != nullptr
			? controlShortcuts()->targetIdFor( m_targetWidget ) : m_targetId;
		if( auto conflict = appShortcuts()->findShortcutConflict( key, exceptId ) )
		{
			const QString consequence = conflict->controlShortcut
				? tr( "The other shortcut will be removed." )
				: tr( "The other shortcut will be disabled (it can be reset later)." );
			const auto answer = QMessageBox::question( this, tr( "Shortcut conflict" ),
				tr( "This key combination is already used by “%1”.\n\nTake it over? %2" )
					.arg( conflict->description, consequence ),
				QMessageBox::Yes | QMessageBox::No, QMessageBox::No );
			if( answer == QMessageBox::Yes )
			{
				appShortcuts()->resolveShortcutConflict( *conflict );
				ok = tryAssign();
			}
		}
	}

	if( !ok )
	{
		QString detail = appShortcuts()->keyConflictDescription( key );
		QMessageBox::warning( this, tr( "Shortcut conflict" ),
			detail.isEmpty()
				? tr( "This key combination is already assigned to another control." )
				: tr( "This key combination is already used by “%1”." ).arg( detail ) );
		return;
	}

	done( QDialog::Accepted );
}


} // namespace lmms::gui

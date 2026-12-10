/*
 * ControlSurfaceDialog.cpp - live view of the controls behind the shortcut list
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

#include "ControlSurfaceDialog.h"

#include <QCheckBox>
#include <QGridLayout>
#include <QGroupBox>
#include <QLabel>
#include <QPointer>
#include <QPushButton>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QSlider>
#include <QVBoxLayout>

#include "AutomatableModel.h"
#include "ControlShortcuts.h"
#include "Fader.h"
#include "Knob.h"
#include "embed.h"

namespace lmms::gui
{

namespace
{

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


struct SurfaceEntry
{
	QString label;
	QString shortcut;
	QWidget* source = nullptr;
};


QString formatValue( float value )
{
	return QString::number( value, 'g', 4 );
}

} // namespace


ControlSurfaceDialog::ControlSurfaceDialog( QWidget* parent ) :
	QDialog( parent )
{
	setWindowTitle( tr( "Control Surface" ) );
	setWindowIcon( embed::getIconPixmap( "automation" ) );
	resize( 640, 560 );

	auto* layout = new QVBoxLayout( this );

	auto* hint = new QLabel( tr( "Every control with a shortcut, in one place. "
		"Drag a knob, fader or slider to move the real control." ), this );
	hint->setWordWrap( true );
	layout->addWidget( hint );

	m_showAllCheck = new QCheckBox( tr( "Show every registered control, not only those with a shortcut" ), this );
	connect( m_showAllCheck, &QCheckBox::toggled, this, [this]() { rebuild(); } );
	layout->addWidget( m_showAllCheck );

	auto* scroll = new QScrollArea( this );
	scroll->setWidgetResizable( true );
	m_rowsWidget = new QWidget( scroll );
	m_rowsLayout = new QVBoxLayout( m_rowsWidget );
	m_rowsLayout->setAlignment( Qt::AlignTop );
	scroll->setWidget( m_rowsWidget );
	layout->addWidget( scroll, 1 );

	auto* closeBtn = new QPushButton( tr( "Close" ), this );
	connect( closeBtn, &QPushButton::clicked, this, &QDialog::accept );
	layout->addWidget( closeBtn );

	rebuild();
}


void ControlSurfaceDialog::rebuild()
{
	while ( QLayoutItem* item = m_rowsLayout->takeAt( 0 ) )
	{
		delete item->widget();
		delete item;
	}

	QList<SurfaceEntry> knobs;
	QList<SurfaceEntry> faders;
	QList<SurfaceEntry> others;

	auto categorize = [&]( const QString& label, const QString& shortcut, QWidget* source ) {
		if ( !source ) { return; }
		AutomatableModel* model = controlShortcuts()->modelFor( source );
		if ( !model ) { return; }

		const SurfaceEntry entry{ label, shortcut, source };
		if ( dynamic_cast<Knob*>( source ) && dynamic_cast<FloatModel*>( model ) )
		{
			knobs.append( entry );
		}
		else if ( dynamic_cast<Fader*>( source ) && dynamic_cast<FloatModel*>( model ) )
		{
			faders.append( entry );
		}
		else
		{
			others.append( entry );
		}
	};

	if ( m_showAllCheck->isChecked() )
	{
		for ( const auto& target : controlShortcuts()->registeredTargets() )
		{
			ControlShortcuts::Binding binding;
			controlShortcuts()->bindingForId( target.id, &binding );
			categorize( target.label, binding.keySequence, target.widget );
		}
	}
	else
	{
		for ( const auto& pair : controlShortcuts()->allBindings() )
		{
			categorize( pair.second.label, pair.second.keySequence,
				controlShortcuts()->widgetForId( pair.first ) );
		}
	}

	auto addGroup = [this]( const QString& title, const QList<SurfaceEntry>& entries ) {
		if ( entries.isEmpty() ) { return; }

		auto* group = new QGroupBox( title, m_rowsWidget );
		auto* grid = new QGridLayout( group );
		grid->setColumnStretch( 1, 1 );

		int row = 0;
		for ( const auto& entry : entries )
		{
			AutomatableModel* model = controlShortcuts()->modelFor( entry.source );
			if ( !model ) { continue; }

			auto* nameLabel = new QLabel(
				entry.label.isEmpty() ? model->fullDisplayName() : entry.label, group );
			nameLabel->setToolTip( entry.shortcut.isEmpty()
				? model->fullDisplayName()
				: tr( "%1\nShortcut: %2" ).arg( model->fullDisplayName(), entry.shortcut ) );
			grid->addWidget( nameLabel, row, 0 );

			QWidget* control = nullptr;
			if ( auto* knobSource = dynamic_cast<Knob*>( entry.source ) )
			{
				auto* knob = new Knob( knobSource->knobNum(), group );
				knob->setModel( static_cast<FloatModel*>( model ) );
				control = knob;
			}
			else if ( auto* faderSource = dynamic_cast<Fader*>( entry.source ) )
			{
				Q_UNUSED( faderSource )
				auto* fader = new Fader( static_cast<FloatModel*>( model ),
					model->fullDisplayName(), group );
				fader->setFixedSize( 23, 116 );
				control = fader;
			}
			else
			{
				control = new ModelSlider( model, group );
			}
			grid->addWidget( control, row, 1, Qt::AlignLeft | Qt::AlignVCenter );

			auto* valueLabel = new QLabel( group );
			valueLabel->setMinimumWidth( 70 );
			auto updateValue = [valueLabel, model]() {
				valueLabel->setText( formatValue( model->value<float>() ) );
			};
			updateValue();
			connect( model, &AutomatableModel::dataChanged, valueLabel, updateValue );
			grid->addWidget( valueLabel, row, 2 );

			auto* rangeLabel = new QLabel( QStringLiteral( "%1 – %2" )
				.arg( formatValue( model->minValue<float>() ),
					formatValue( model->maxValue<float>() ) ), group );
			rangeLabel->setToolTip( tr( "Minimum and maximum value of this control" ) );
			grid->addWidget( rangeLabel, row, 3 );

			++row;
		}

		m_rowsLayout->addWidget( group );
	};

	addGroup( tr( "Knobs" ), knobs );
	addGroup( tr( "Faders" ), faders );
	addGroup( tr( "Sliders and other controls" ), others );
}


} // namespace lmms::gui

/*
 * VelocityMappingDialog.cpp - editor for velocity-to-control mappings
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

#include "VelocityMappingDialog.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QTableWidget>
#include <QVBoxLayout>

#include "AutomatableModel.h"
#include "Engine.h"
#include "Instrument.h"
#include "ProjectJournal.h"

namespace lmms::gui
{

VelocityMappingDialog::VelocityMappingDialog( InstrumentTrack* track, QWidget* parent ) :
	QDialog( parent ),
	m_track( track )
{
	setWindowTitle( tr( "Velocity mappings" ) );
	resize( 760, 340 );

	auto* layout = new QVBoxLayout( this );
	auto* hint = new QLabel( tr( "Bind any instrument control to the velocity of the played note. "
		"The control is set to Min at velocity 0 and to Max at velocity 127 (Invert swaps them)." ), this );
	hint->setWordWrap( true );
	layout->addWidget( hint );

	QList<AutomatableModel*> models = track->findChildren<AutomatableModel*>();
	if( track->instrument() )
	{
		models.append( track->instrument()->findChildren<AutomatableModel*>() );
	}
	for( auto* model : models )
	{
		if( model && !model->displayName().isEmpty() )
		{
			m_models.append( model );
		}
	}

	m_table = new QTableWidget( 0, 6, this );
	m_table->setHorizontalHeaderLabels( { tr( "Target" ), tr( "Min" ), tr( "Max" ),
		tr( "Invert" ), tr( "On" ), QString() } );
	m_table->horizontalHeader()->setSectionResizeMode( 0, QHeaderView::Stretch );
	m_table->horizontalHeader()->setStretchLastSection( true );
	m_table->verticalHeader()->hide();
	layout->addWidget( m_table, 1 );

	for( const auto& mapping : track->velocityMappings() )
	{
		addRow( mapping );
	}
	if( m_table->rowCount() == 0 )
	{
		addRow();
	}

	auto* addButton = new QPushButton( tr( "Add mapping" ), this );
	connect( addButton, &QPushButton::clicked, this, [this] { addRow(); } );
	layout->addWidget( addButton );

	auto* buttons = new QDialogButtonBox( QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this );
	connect( buttons, &QDialogButtonBox::accepted, this, &QDialog::accept );
	connect( buttons, &QDialogButtonBox::rejected, this, &QDialog::reject );
	layout->addWidget( buttons );
}




void VelocityMappingDialog::accept()
{
	auto& mappings = m_track->velocityMappings();
	mappings.clear();
	for( int row = 0; row < m_table->rowCount(); ++row )
	{
		auto* target = qobject_cast<QComboBox*>( m_table->cellWidget( row, 0 ) );
		auto* minSpin = qobject_cast<QDoubleSpinBox*>( m_table->cellWidget( row, 1 ) );
		auto* maxSpin = qobject_cast<QDoubleSpinBox*>( m_table->cellWidget( row, 2 ) );
		auto* invert = qobject_cast<QCheckBox*>( m_table->cellWidget( row, 3 ) );
		auto* enabled = qobject_cast<QCheckBox*>( m_table->cellWidget( row, 4 ) );
		if( !target || !minSpin || !maxSpin || target->currentData().toUInt() == 0 )
		{
			continue;
		}

		InstrumentTrack::VelocityMapping mapping;
		mapping.targetId = target->currentData().toUInt();
		mapping.minValue = static_cast<float>( minSpin->value() );
		mapping.maxValue = static_cast<float>( maxSpin->value() );
		mapping.invert = invert && invert->isChecked();
		mapping.enabled = !enabled || enabled->isChecked();
		mappings.push_back( mapping );
	}
	QDialog::accept();
}




jo_id_t VelocityMappingDialog::resolvedId( const InstrumentTrack::VelocityMapping& mapping ) const
{
	if( !mapping.targetIsSavedId )
	{
		return mapping.targetId;
	}
	auto* journal = Engine::projectJournal();
	if( journal == nullptr )
	{
		return mapping.targetId;
	}
	for( const auto id : { mapping.targetId,
		ProjectJournal::idFromSave( mapping.targetId ),
		ProjectJournal::idToSave( mapping.targetId ) } )
	{
		if( auto* object = journal->journallingObject( id ) )
		{
			if( dynamic_cast<AutomatableModel*>( object ) )
			{
				return id;
			}
		}
	}
	return mapping.targetId;
}




void VelocityMappingDialog::addRow( const InstrumentTrack::VelocityMapping& mapping )
{
	const int row = m_table->rowCount();
	m_table->insertRow( row );

	auto* target = new QComboBox( m_table );
	const jo_id_t wantedId = resolvedId( mapping );
	for( auto* model : m_models )
	{
		target->addItem( QString( "%1  [%2]" ).arg( model->displayName(), model->objectName() ),
			QVariant::fromValue<uint>( model->id() ) );
		if( model->id() == wantedId )
		{
			target->setCurrentIndex( target->count() - 1 );
		}
	}
	m_table->setCellWidget( row, 0, target );

	auto* minSpin = new QDoubleSpinBox( m_table );
	minSpin->setRange( -1000000.0, 1000000.0 );
	minSpin->setDecimals( 4 );
	minSpin->setValue( mapping.minValue );
	m_table->setCellWidget( row, 1, minSpin );

	auto* maxSpin = new QDoubleSpinBox( m_table );
	maxSpin->setRange( -1000000.0, 1000000.0 );
	maxSpin->setDecimals( 4 );
	maxSpin->setValue( mapping.maxValue );
	m_table->setCellWidget( row, 2, maxSpin );

	auto* invert = new QCheckBox( m_table );
	invert->setChecked( mapping.invert );
	m_table->setCellWidget( row, 3, invert );

	auto* enabled = new QCheckBox( m_table );
	enabled->setChecked( mapping.enabled );
	m_table->setCellWidget( row, 4, enabled );

	auto* remove = new QPushButton( tr( "Remove" ), m_table );
	connect( remove, &QPushButton::clicked, this, [this, remove] {
		for( int r = 0; r < m_table->rowCount(); ++r )
		{
			if( m_table->cellWidget( r, 5 ) == remove )
			{
				m_table->removeRow( r );
				break;
			}
		}
	} );
	m_table->setCellWidget( row, 5, remove );
}

} // namespace lmms::gui

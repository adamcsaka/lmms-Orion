/*
 * VelocityMappingDialog.cpp - editor for trigger-to-control mappings
 *
 * This file is part of LMMS - https://lmms.io
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public
 * License as published by the Free Software version 2
 * of the License, or (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * General Public License for more details.  You should have received
 * a copy of the GNU General Public License along with this program;
 * if not, write to the Free Software Foundation, Inc., 51 Franklin
 * Street, Fifth Floor, Boston, MA 02110-1301 USA.
 *
 */

#include "VelocityMappingDialog.h"

#include <QCheckBox>
#include <QComboBox>
#include <QCompleter>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QSpinBox>
#include <QTableWidget>
#include <QVBoxLayout>

#include "AutomatableModel.h"
#include "Engine.h"
#include "Instrument.h"
#include "Mixer.h"
#include "PatternStore.h"
#include "ProjectJournal.h"
#include "Song.h"
#include "Track.h"

namespace lmms::gui
{

namespace
{

	//! Human-readable name of a trigger source.
	QString triggerName( InstrumentTrack::MappingTriggerType type )
	{
		using MTT = InstrumentTrack::MappingTriggerType;
		switch( type )
		{
			case MTT::NoteVelocity: return VelocityMappingDialog::tr( "Note velocity" );
			case MTT::NotePanning: return VelocityMappingDialog::tr( "Note panning" );
			case MTT::NoteKey: return VelocityMappingDialog::tr( "Note key" );
			case MTT::NoteLength: return VelocityMappingDialog::tr( "Note length (1 bar = 100%)" );
			case MTT::NoteDetuning: return VelocityMappingDialog::tr( "Note pitch bend" );
			case MTT::MidiCC: return VelocityMappingDialog::tr( "MIDI CC" );
			case MTT::PitchBend: return VelocityMappingDialog::tr( "MIDI pitch bend" );
			case MTT::ChannelPressure: return VelocityMappingDialog::tr( "MIDI channel pressure" );
		}
		return VelocityMappingDialog::tr( "Unknown" );
	}

	//! True when the trigger needs the MIDI channel field.
	bool usesChannel( InstrumentTrack::MappingTriggerType type )
	{
		using MTT = InstrumentTrack::MappingTriggerType;
		return type == MTT::MidiCC || type == MTT::PitchBend || type == MTT::ChannelPressure;
	}

	//! True when the trigger needs the controller-number field.
	bool usesController( InstrumentTrack::MappingTriggerType type )
	{
		return type == InstrumentTrack::MappingTriggerType::MidiCC;
	}

	//! Label a target model with its nearest named parents, e.g.
	//! "Track name › Effect › Volume".
	QString modelLabel( AutomatableModel* m )
	{
		QStringList parts{ m->displayName() };
		for( QObject* p = m->parent(); p != nullptr; p = p->parent() )
		{
			if( auto* am = qobject_cast<AutomatableModel*>( p ) )
			{
				if( !am->displayName().isEmpty() && parts.size() < 4 )
				{
					parts.prepend( am->displayName() );
				}
			}
			else if( auto* t = qobject_cast<Track*>( p ) )
			{
				parts.prepend( t->name() );
				break;
			}
		}
		return parts.join( QStringLiteral( " \xe2\x80\xba " ) );
	}

} // namespace




VelocityMappingDialog::VelocityMappingDialog( InstrumentTrack* track, QWidget* parent,
	AutomatableModel* presetTarget ) :
	QDialog( parent ),
	m_track( track )
{
	setWindowTitle( tr( "Control mappings (VMAP)" ) );
	resize( 1180, 420 );

	// Resolve saved target ids against the live project first, so rows
	// show the real control names after a project load.
	track->resolveVelocityMappingTargets();

	auto* layout = new QVBoxLayout( this );
	auto* hint = new QLabel( tr( "Bind any control in the project to a trigger source: "
		"the played note's velocity, panning, key, length or pitch bend, or a MIDI CC / "
		"pitch bend / channel pressure. Each mapping scales the trigger (0-100%) into the "
		"Min..Max range of the target. When several mappings hit the same control, "
		"their ranges add up. MIDI mappings listen on the track's MIDI input "
		"(channel 0 = any channel)." ), this );
	hint->setWordWrap( true );
	layout->addWidget( hint );

	// Collect every automatable model in the whole project so any control on
	// any track, instrument, effect or mixer channel can be a target.
	QSet<jo_id_t> seen;
	auto collect = [&models = m_models, &seen]( QObject* root )
	{
		if( root == nullptr ) { return; }
		const auto found = root->findChildren<AutomatableModel*>();
		for( auto* model : found )
		{
			if( model && !model->displayName().isEmpty() && !seen.contains( model->id() ) )
			{
				seen.insert( model->id() );
				models.append( model );
			}
		}
	};
	collect( Engine::getSong() );
	collect( dynamic_cast<QObject*>( Engine::patternStore() ) );
	collect( dynamic_cast<QObject*>( Engine::mixer() ) );
	// The dialog's own track is not necessarily a child of the containers
	// above (e.g. while it is being created), so add it explicitly.
	for( auto* model : track->findChildren<AutomatableModel*>() )
	{
		if( model && !model->displayName().isEmpty() && !seen.contains( model->id() ) )
		{
			seen.insert( model->id() );
			m_models.append( model );
		}
	}
	if( track->instrument() )
	{
		for( auto* model : track->instrument()->findChildren<AutomatableModel*>() )
		{
			if( model && !model->displayName().isEmpty() && !seen.contains( model->id() ) )
			{
				seen.insert( model->id() );
				m_models.append( model );
			}
		}
	}
	std::sort( m_models.begin(), m_models.end(), []( const AutomatableModel* a, const AutomatableModel* b )
	{
		return modelLabel( const_cast<AutomatableModel*>( a ) )
			< modelLabel( const_cast<AutomatableModel*>( b ) );
	} );

	m_table = new QTableWidget( 0, 9, this );
	m_table->setHorizontalHeaderLabels( { tr( "Source" ), tr( "Ch" ), tr( "CC" ),
		tr( "Target" ), tr( "Min" ), tr( "Max" ),
		tr( "Invert" ), tr( "On" ), QString() } );
	m_table->horizontalHeader()->setSectionResizeMode( 3, QHeaderView::Stretch );
	m_table->horizontalHeader()->setSectionResizeMode( 0, QHeaderView::ResizeToContents );
	m_table->verticalHeader()->hide();
	layout->addWidget( m_table, 1 );

	for( const auto& mapping : track->velocityMappings() )
	{
		addRow( mapping );
	}
	if( presetTarget != nullptr )
	{
		// Pre-fill a row bound to the control the user right-clicked, with
		// the trigger range mapped onto the control's full range.
		InstrumentTrack::VelocityMapping mapping;
		mapping.targetId = presetTarget->id();
		mapping.minValue = presetTarget->minValue<float>();
		mapping.maxValue = presetTarget->maxValue<float>();
		presetTarget->setSaveJournalId( true );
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
		auto* source = qobject_cast<QComboBox*>( m_table->cellWidget( row, 0 ) );
		auto* channelSpin = qobject_cast<QSpinBox*>( m_table->cellWidget( row, 1 ) );
		auto* ccSpin = qobject_cast<QSpinBox*>( m_table->cellWidget( row, 2 ) );
		auto* target = qobject_cast<QComboBox*>( m_table->cellWidget( row, 3 ) );
		auto* minSpin = qobject_cast<QDoubleSpinBox*>( m_table->cellWidget( row, 4 ) );
		auto* maxSpin = qobject_cast<QDoubleSpinBox*>( m_table->cellWidget( row, 5 ) );
		auto* invert = qobject_cast<QCheckBox*>( m_table->cellWidget( row, 6 ) );
		auto* enabled = qobject_cast<QCheckBox*>( m_table->cellWidget( row, 7 ) );
		if( !source || !target || !minSpin || !maxSpin )
		{
			continue;
		}

		const int targetIndex = target->findText( target->currentText() );
		const jo_id_t chosenId = targetIndex >= 0
			? target->itemData( targetIndex ).toUInt() : 0;
		if( chosenId == 0 )
		{
			continue;
		}

		InstrumentTrack::VelocityMapping mapping;
		mapping.triggerType = static_cast<InstrumentTrack::MappingTriggerType>(
			source->currentData().toInt() );
		mapping.midiChannel = channelSpin ? channelSpin->value() : 0;
		mapping.midiController = ccSpin ? ccSpin->value() : 0;
		mapping.targetId = chosenId;
		// Make sure the target's journal id is written on the next save,
		// even for models that would otherwise serialize as plain attributes.
		for( auto* model : m_models )
		{
			if( model->id() == mapping.targetId )
			{
				model->setSaveJournalId( true );
				break;
			}
		}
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




void VelocityMappingDialog::fillSourceCombo( QComboBox* combo,
	InstrumentTrack::MappingTriggerType type ) const
{
	using MTT = InstrumentTrack::MappingTriggerType;
	const std::array<MTT, 8> all = { MTT::NoteVelocity, MTT::NotePanning, MTT::NoteKey,
		MTT::NoteLength, MTT::NoteDetuning, MTT::MidiCC, MTT::PitchBend, MTT::ChannelPressure };
	for( const auto t : all )
	{
		combo->addItem( triggerName( t ), static_cast<int>( t ) );
		if( t == type )
		{
			combo->setCurrentIndex( combo->count() - 1 );
		}
	}
}




void VelocityMappingDialog::addRow( const InstrumentTrack::VelocityMapping& mapping )
{
	const int row = m_table->rowCount();
	m_table->insertRow( row );

	auto* source = new QComboBox( m_table );
	fillSourceCombo( source, mapping.triggerType );
	m_table->setCellWidget( row, 0, source );

	auto* channelSpin = new QSpinBox( m_table );
	channelSpin->setRange( 0, 16 );
	channelSpin->setSpecialValueText( tr( "any" ) );
	channelSpin->setValue( mapping.midiChannel );
	m_table->setCellWidget( row, 1, channelSpin );

	auto* ccSpin = new QSpinBox( m_table );
	ccSpin->setRange( 0, 127 );
	ccSpin->setValue( mapping.midiController );
	m_table->setCellWidget( row, 2, ccSpin );

	auto syncFields = [channelSpin, ccSpin]( int typeInt )
	{
		const auto t = static_cast<InstrumentTrack::MappingTriggerType>( typeInt );
		channelSpin->setEnabled( usesChannel( t ) );
		ccSpin->setEnabled( usesController( t ) );
	};
	syncFields( source->currentData().toInt() );
	connect( source, QOverload<int>::of( &QComboBox::currentIndexChanged ), m_table, syncFields );

	auto* target = new QComboBox( m_table );
	target->setEditable( true );
	const jo_id_t wantedId = resolvedId( mapping );
	bool matched = false;
	for( auto* model : m_models )
	{
		target->addItem( modelLabel( model ), QVariant::fromValue<uint>( model->id() ) );
		if( model->id() == wantedId )
		{
			target->setCurrentIndex( target->count() - 1 );
			matched = true;
		}
	}
	if( !matched )
	{
		// No live model carries the stored id (broken link from an older
		// project, or a brand-new empty row). Keep the stored id visible
		// instead of silently retargeting to the first entry; a data of 0
		// makes accept() drop the row until a real target is chosen.
		target->addItem( wantedId != 0
			? tr( "(unresolved target)" ) : tr( "(choose target)" ),
			QVariant::fromValue<uint>( wantedId ) );
		target->setCurrentIndex( target->count() - 1 );
	}
	auto* completer = new QCompleter( target );
	completer->setCompletionMode( QCompleter::PopupCompletion );
	completer->setFilterMode( Qt::MatchContains );
	target->setCompleter( completer );
	m_table->setCellWidget( row, 3, target );

	auto* minSpin = new QDoubleSpinBox( m_table );
	minSpin->setRange( -1000000.0, 1000000.0 );
	minSpin->setDecimals( 4 );
	minSpin->setValue( mapping.minValue );
	m_table->setCellWidget( row, 4, minSpin );

	auto* maxSpin = new QDoubleSpinBox( m_table );
	maxSpin->setRange( -1000000.0, 1000000.0 );
	maxSpin->setDecimals( 4 );
	maxSpin->setValue( mapping.maxValue );
	m_table->setCellWidget( row, 5, maxSpin );

	auto* invert = new QCheckBox( m_table );
	invert->setChecked( mapping.invert );
	m_table->setCellWidget( row, 6, invert );

	auto* enabled = new QCheckBox( m_table );
	enabled->setChecked( mapping.enabled );
	m_table->setCellWidget( row, 7, enabled );

	auto* remove = new QPushButton( tr( "Remove" ), m_table );
	connect( remove, &QPushButton::clicked, this, [this, remove] {
		for( int r = 0; r < m_table->rowCount(); ++r )
		{
			if( m_table->cellWidget( r, 8 ) == remove )
			{
				m_table->removeRow( r );
				break;
			}
		}
	} );
	m_table->setCellWidget( row, 8, remove );
}

} // namespace lmms::gui

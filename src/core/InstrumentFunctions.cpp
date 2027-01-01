/*
 * InstrumentFunctions.cpp - models for instrument-function-tab
 *
 * Copyright (c) 2004-2014 Tobias Doerffel <tobydox/at/users.sourceforge.net>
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


#include "InstrumentFunctions.h"
#include "AudioEngine.h"
#include "embed.h"
#include "Engine.h"
#include "InstrumentTrack.h"
#include "lmms_math.h"
#include "PresetPreviewPlayHandle.h"

#include <vector>
#include <algorithm>

namespace lmms
{

std::array<InstrumentFunctionNoteStacking::ChordTable::Init, InstrumentFunctionNoteStacking::NUM_CHORD_TABLES>
	InstrumentFunctionNoteStacking::ChordTable::s_initTable
	= std::array<InstrumentFunctionNoteStacking::ChordTable::Init, NUM_CHORD_TABLES>
{{
	{QT_TR_NOOP("octave"), {0, -1}},
	{QT_TR_NOOP("Major"), {0, 4, 7, -1}},
	{QT_TR_NOOP("Majb5"), {0, 4, 6, -1}},
	{QT_TR_NOOP("minor"), {0, 3, 7, -1}},
	{QT_TR_NOOP("minb5"), {0, 3, 6, -1}},
	{QT_TR_NOOP("sus2"), {0, 2, 7, -1}},
	{QT_TR_NOOP("sus4"), {0, 5, 7, -1}},
	{QT_TR_NOOP("aug"), {0, 4, 8, -1}},
	{QT_TR_NOOP("augsus4"), {0, 5, 8, -1}},
	{QT_TR_NOOP("tri"), {0, 3, 6, 9, -1}},

	{QT_TR_NOOP("6"), {0, 4, 7, 9, -1}},
	{QT_TR_NOOP("6sus4"), {0, 5, 7, 9, -1}},
	{QT_TR_NOOP("6add9"), {0, 4, 7, 9, 14, -1}},
	{QT_TR_NOOP("m6"), {0, 3, 7, 9, -1}},
	{QT_TR_NOOP("m6add9"), {0, 3, 7, 9, 14, -1}},

	{QT_TR_NOOP("7"), {0, 4, 7, 10, -1}},
	{QT_TR_NOOP("7sus4"), {0, 5, 7, 10, -1}},
	{QT_TR_NOOP("7#5"), {0, 4, 8, 10, -1}},
	{QT_TR_NOOP("7b5"), {0, 4, 6, 10, -1}},
	{QT_TR_NOOP("7#9"), {0, 4, 7, 10, 15, -1}},
	{QT_TR_NOOP("7b9"), {0, 4, 7, 10, 13, -1}},
	{QT_TR_NOOP("7#5#9"), {0, 4, 8, 10, 15, -1}},
	{QT_TR_NOOP("7#5b9"), {0, 4, 8, 10, 13, -1}},
	{QT_TR_NOOP("7b5b9"), {0, 4, 6, 10, 13, -1}},
	{QT_TR_NOOP("7add11"), {0, 4, 7, 10, 17, -1}},
	{QT_TR_NOOP("7add13"), {0, 4, 7, 10, 21, -1}},
	{QT_TR_NOOP("7#11"), {0, 4, 7, 10, 18, -1}},
	{QT_TR_NOOP("Maj7"), {0, 4, 7, 11, -1}},
	{QT_TR_NOOP("Maj7b5"), {0, 4, 6, 11, -1}},
	{QT_TR_NOOP("Maj7#5"), {0, 4, 8, 11, -1}},
	{QT_TR_NOOP("Maj7#11"), {0, 4, 7, 11, 18, -1}},
	{QT_TR_NOOP("Maj7add13"), {0, 4, 7, 11, 21, -1}},
	{QT_TR_NOOP("m7"), {0, 3, 7, 10, -1}},
	{QT_TR_NOOP("m7b5"), {0, 3, 6, 10, -1}},
	{QT_TR_NOOP("m7b9"), {0, 3, 7, 10, 13, -1}},
	{QT_TR_NOOP("m7add11"), {0, 3, 7, 10, 17, -1}},
	{QT_TR_NOOP("m7add13"), {0, 3, 7, 10, 21, -1}},
	{QT_TR_NOOP("m-Maj7"), {0, 3, 7, 11, -1}},
	{QT_TR_NOOP("m-Maj7add11"), {0, 3, 7, 11, 17, -1}},
	{QT_TR_NOOP("m-Maj7add13"), {0, 3, 7, 11, 21, -1}},

	{QT_TR_NOOP("9"), {0, 4, 7, 10, 14, -1}},
	{QT_TR_NOOP("9sus4"), {0, 5, 7, 10, 14, -1}},
	{QT_TR_NOOP("add9"), {0, 4, 7, 14, -1}},
	{QT_TR_NOOP("9#5"), {0, 4, 8, 10, 14, -1}},
	{QT_TR_NOOP("9b5"), {0, 4, 6, 10, 14, -1}},
	{QT_TR_NOOP("9#11"), {0, 4, 7, 10, 14, 18, -1}},
	{QT_TR_NOOP("9b13"), {0, 4, 7, 10, 14, 20, -1}},
	{QT_TR_NOOP("Maj9"), {0, 4, 7, 11, 14, -1}},
	{QT_TR_NOOP("Maj9sus4"), {0, 5, 7, 11, 15, -1}},
	{QT_TR_NOOP("Maj9#5"), {0, 4, 8, 11, 14, -1}},
	{QT_TR_NOOP("Maj9#11"), {0, 4, 7, 11, 14, 18, -1}},
	{QT_TR_NOOP("m9"), {0, 3, 7, 10, 14, -1}},
	{QT_TR_NOOP("madd9"), {0, 3, 7, 14, -1}},
	{QT_TR_NOOP("m9b5"), {0, 3, 6, 10, 14, -1}},
	{QT_TR_NOOP("m9-Maj7"), {0, 3, 7, 11, 14, -1}},

	{QT_TR_NOOP("11"), {0, 4, 7, 10, 14, 17, -1}},
	{QT_TR_NOOP("11b9"), {0, 4, 7, 10, 13, 17, -1}},
	{QT_TR_NOOP("Maj11"), {0, 4, 7, 11, 14, 17, -1}},
	{QT_TR_NOOP("m11"), {0, 3, 7, 10, 14, 17, -1}},
	{QT_TR_NOOP("m-Maj11"), {0, 3, 7, 11, 14, 17, -1}},

	{QT_TR_NOOP("13"), {0, 4, 7, 10, 14, 21, -1}},
	{QT_TR_NOOP("13#9"), {0, 4, 7, 10, 15, 21, -1}},
	{QT_TR_NOOP("13b9"), {0, 4, 7, 10, 13, 21, -1}},
	{QT_TR_NOOP("13b5b9"), {0, 4, 6, 10, 13, 21, -1}},
	{QT_TR_NOOP("Maj13"), {0, 4, 7, 11, 14, 21, -1}},
	{QT_TR_NOOP("m13"), {0, 3, 7, 10, 14, 21, -1}},
	{QT_TR_NOOP("m-Maj13"), {0, 3, 7, 11, 14, 21, -1}},

	{QT_TR_NOOP("Major"), {0, 2, 4, 5, 7, 9, 11, -1}},
	{QT_TR_NOOP("Harmonic minor"), {0, 2, 3, 5, 7, 8, 11, -1}},
	{QT_TR_NOOP("Melodic minor"), {0, 2, 3, 5, 7, 9, 11, -1}},
	{QT_TR_NOOP("Whole tone"), {0, 2, 4, 6, 8, 10, -1}},
	{QT_TR_NOOP("Diminished"), {0, 2, 3, 5, 6, 8, 9, 11, -1}},
	{QT_TR_NOOP("Major pentatonic"), {0, 2, 4, 7, 9, -1}},
	{QT_TR_NOOP("Minor pentatonic"), {0, 3, 5, 7, 10, -1}},
	{QT_TR_NOOP("Jap in sen"), {0, 1, 5, 7, 10, -1}},
	{QT_TR_NOOP("Major bebop"), {0, 2, 4, 5, 7, 8, 9, 11, -1}},
	{QT_TR_NOOP("Dominant bebop"), {0, 2, 4, 5, 7, 9, 10, 11, -1}},
	{QT_TR_NOOP("Blues"), {0, 3, 5, 6, 7, 10, -1}},
	{QT_TR_NOOP("Arabic"), {0, 1, 4, 5, 7, 8, 11, -1}},
	{QT_TR_NOOP("Enigmatic"), {0, 1, 4, 6, 8, 10, 11, -1}},
	{QT_TR_NOOP("Neopolitan"), {0, 1, 3, 5, 7, 9, 11, -1}},
	{QT_TR_NOOP("Neopolitan minor"), {0, 1, 3, 5, 7, 8, 11, -1}},
	{QT_TR_NOOP("Hungarian minor"), {0, 2, 3, 6, 7, 8, 11, -1}},
	{QT_TR_NOOP("Dorian"), {0, 2, 3, 5, 7, 9, 10, -1}},
	{QT_TR_NOOP("Phrygian"), {0, 1, 3, 5, 7, 8, 10, -1}},
	{QT_TR_NOOP("Lydian"), {0, 2, 4, 6, 7, 9, 11, -1}},
	{QT_TR_NOOP("Mixolydian"), {0, 2, 4, 5, 7, 9, 10, -1}},
	{QT_TR_NOOP("Aeolian"), {0, 2, 3, 5, 7, 8, 10, -1}},
	{QT_TR_NOOP("Locrian"), {0, 1, 3, 5, 6, 8, 10, -1}},
	{QT_TR_NOOP("Minor"), {0, 2, 3, 5, 7, 8, 10, -1}},
	{QT_TR_NOOP("Chromatic"), {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, -1}},
	{QT_TR_NOOP("Half-Whole Diminished"), {0, 1, 3, 4, 6, 7, 9, 10, -1}},

	{QT_TR_NOOP("5"), {0, 7, -1}},
	{QT_TR_NOOP("Phrygian dominant"), {0, 1, 4, 5, 7, 8, 10, -1}},
	{QT_TR_NOOP("Persian"), {0, 1, 4, 5, 6, 8, 11, -1}}
  }};

InstrumentFunctionNoteStacking::Chord::Chord( const char * n, const ChordSemiTones & semi_tones ) :
	m_name(tr(n))
{
	for( m_size = 0; m_size < MAX_CHORD_POLYPHONY; m_size++ )
	{
		if( semi_tones[m_size] == -1 )
		{
			break;
		}

		m_semiTones[m_size] = semi_tones[m_size];
	}
}




bool InstrumentFunctionNoteStacking::Chord::hasSemiTone( int8_t semi_tone ) const
{
	for( int i = 0; i < size(); ++i )
	{
		if( semi_tone == m_semiTones[i] )
		{
			return true;
		}
	}
	return false;
}




InstrumentFunctionNoteStacking::ChordTable::ChordTable()
{
	for (const auto& chord : s_initTable)
	{
		m_chords.emplace_back(chord.m_name, chord.m_semiTones);
	}
}




const InstrumentFunctionNoteStacking::Chord & InstrumentFunctionNoteStacking::ChordTable::getByName( const QString & name, bool is_scale ) const
{
	for (const auto& chord : m_chords)
	{
		if (chord.getName() == name && is_scale == chord.isScale())
		{
			return chord;
		}
	}

	static Chord empty;
	return empty;
}




InstrumentFunctionNoteStacking::InstrumentFunctionNoteStacking( Model * _parent ) :
	Model( _parent, tr( "Chords" ) ),
	m_chordsEnabledModel( false, this ),
	m_chordsModel( this, tr( "Chord type" ) ),
	m_chordRangeModel( 1.0f, 1.0f, 9.0f, 1.0f, this, tr( "Chord range" ) )
{
	const ChordTable & chord_table = ChordTable::getInstance();

	for (const auto& chord : chord_table.chords())
	{
		m_chordsModel.addItem(chord.getName());
	}
}







void InstrumentFunctionNoteStacking::processNote( NotePlayHandle * _n )
{
	if (!_n || !_n->instrumentTrack())
	{
		return;
	}

	const int base_note_key = _n->key();
	const ChordTable & chord_table = ChordTable::getInstance();
	// we add chord-subnotes to note if either note is a base-note and
	// arpeggio is not used or note is part of an arpeggio
	// at the same time we only add sub-notes if nothing of the note was
	// played yet, because otherwise we would add chord-subnotes every
	// time an audio-buffer is rendered...
	if( ( _n->origin() == NotePlayHandle::Origin::Arpeggio || ( _n->hasParent() == false && _n->instrumentTrack()->isArpeggioEnabled() == false ) ) &&
			_n->totalFramesPlayed() == 0 &&
			m_chordsEnabledModel.value() == true && ! _n->isReleased() )
	{
		// then insert sub-notes for chord
		const int selected_chord = m_chordsModel.value();
		if (selected_chord < 0 || selected_chord >= static_cast<int>(chord_table.chords().size()))
		{
			return;
		}

		for( int octave_cnt = 0; octave_cnt < m_chordRangeModel.value(); ++octave_cnt )
		{
			const int sub_note_key_base = base_note_key + octave_cnt * KeysPerOctave;

			// process all notes in the chord
			for( int i = 0; i < chord_table.chords()[selected_chord].size(); ++i )
			{
				// add interval to sub-note-key
				const int sub_note_key = sub_note_key_base + (int) chord_table.chords()[selected_chord][i];
				// maybe we're out of range -> let's get outta
				// here!
				if( sub_note_key > NumKeys )
				{
					break;
				}
				// create copy of base-note
				Note note_copy( _n->length(), 0, sub_note_key, _n->getVolume(), _n->getPanning(), _n->detuning(), _n->volumeAutomation() );

				// create sub-note-play-handle, only note is
				// different
				Engine::audioEngine()->addPlayHandle(
						NotePlayHandleManager::acquire( _n->instrumentTrack(), _n->offset(), _n->frames(), note_copy,
									_n, -1, NotePlayHandle::Origin::NoteStacking )
						);
			}
		}
	}
}




void InstrumentFunctionNoteStacking::saveSettings( QDomDocument & _doc, QDomElement & _this )
{
	m_chordsEnabledModel.saveSettings( _doc, _this, "chord-enabled" );
	m_chordsModel.saveSettings( _doc, _this, "chord" );
	m_chordRangeModel.saveSettings( _doc, _this, "chordrange" );
}




void InstrumentFunctionNoteStacking::loadSettings( const QDomElement & _this )
{
	m_chordsEnabledModel.loadSettings( _this, "chord-enabled" );
	m_chordsModel.loadSettings( _this, "chord" );
	m_chordRangeModel.loadSettings( _this, "chordrange" );
}







InstrumentFunctionArpeggio::InstrumentFunctionArpeggio( Model * _parent ) :
	Model( _parent, tr( "Arpeggio" ) ),
	m_arpEnabledModel( false ),
	m_arpModel( this, tr( "Arpeggio type" ) ),
	m_arpRangeModel( 1.0f, 1.0f, 9.0f, 1.0f, this, tr( "Arpeggio range" ) ),
	m_arpRepeatsModel( 1.0f, 1.0f, 8.0f, 1.0f, this, tr( "Note repeats" ) ),
	m_arpCycleModel( 0.0f, 0.0f, 6.0f, 1.0f, this, tr( "Cycle steps" ) ),
	m_arpSkipModel( 0.0f, 0.0f, 100.0f, 1.0f, this, tr( "Skip rate" ) ),
	m_arpMissModel( 0.0f, 0.0f, 100.0f, 1.0f, this, tr( "Miss rate" ) ),
	m_arpTimeModel( 200.0f, 25.0f, 2000.0f, 0.1f, 2000, this, tr( "Arpeggio time" ) ),
	m_arpGateModel( 100.0f, 1.0f, 200.0f, 0.1f, this, tr( "Arpeggio gate" ) ),
	m_arpHumanizeModel( 0.0f, 0.0f, 100.0f, 1.0f, this, tr( "Arpeggio humanize" ) ),
	m_arpVelocityRandomModel( 0.0f, 0.0f, 100.0f, 1.0f, this, tr( "Arpeggio velocity randomization" ) ),
	m_arpDirectionModel( this, tr( "Arpeggio direction" ) ),
	m_arpModeModel( this, tr( "Arpeggio mode" ) )
{
	const InstrumentFunctionNoteStacking::ChordTable & chord_table = InstrumentFunctionNoteStacking::ChordTable::getInstance();
	for (auto& chord : chord_table.chords())
	{
		m_arpModel.addItem(chord.getName());
	}

	m_arpDirectionModel.addItem( tr( "Up" ), std::make_unique<PixmapLoader>( "arp_up" ) );
	m_arpDirectionModel.addItem( tr( "Down" ), std::make_unique<PixmapLoader>( "arp_down" ) );
	m_arpDirectionModel.addItem( tr( "Up and down" ), std::make_unique<PixmapLoader>( "arp_up_and_down" ) );
	m_arpDirectionModel.addItem( tr( "Down and up" ), std::make_unique<PixmapLoader>( "arp_up_and_down" ) );
	m_arpDirectionModel.addItem( tr( "Random" ), std::make_unique<PixmapLoader>( "arp_random" ) );
	m_arpDirectionModel.setInitValue( static_cast<float>(ArpDirection::Up) );

	m_arpModeModel.addItem( tr( "Free" ), std::make_unique<PixmapLoader>( "arp_free" ) );
	m_arpModeModel.addItem( tr( "Sort" ), std::make_unique<PixmapLoader>( "arp_sort" ) );
	m_arpModeModel.addItem( tr( "Sync" ), std::make_unique<PixmapLoader>( "arp_sync" ) );
}






void InstrumentFunctionArpeggio::processNote( NotePlayHandle * _n )
{
	if (!_n || !_n->instrumentTrack())
	{
		return;
	}

	const int base_note_key = _n->key();
	if( _n->origin() == NotePlayHandle::Origin::Arpeggio ||
		_n->origin() == NotePlayHandle::Origin::NoteStacking ||
		!m_arpEnabledModel.value() ||
		_n->isReleased() )
	{
		return;
	}

	// Set master note if not playing arp note or it will play as an ordinary note
	_n->setMasterNote();

	const int selected_arp = m_arpModel.value();
	const auto arpMode = static_cast<ArpMode>(m_arpModeModel.value());

	ConstNotePlayHandleList cnphv = NotePlayHandle::nphsOfInstrumentTrack(_n->instrumentTrack());

	if(cnphv.isEmpty())
	{
		// maybe we're playing only a preset-preview-note?
		cnphv = PresetPreviewPlayHandle::nphsOfInstrumentTrack( _n->instrumentTrack() );
		if( cnphv.isEmpty() )
		{
			cnphv.push_back( _n );
		}
	}

	// avoid playing same key for all
	// currently playing notes if sort mode is enabled
	if (arpMode == ArpMode::Sort && _n != cnphv.first()) { return; }

	const InstrumentFunctionNoteStacking::ChordTable & chord_table = InstrumentFunctionNoteStacking::ChordTable::getInstance();
	if (selected_arp < 0 || selected_arp >= static_cast<int>(chord_table.chords().size()))
	{
		return;
	}

	const int cur_chord_size = chord_table.chords()[selected_arp].size();
	if (cur_chord_size <= 0)
	{
		return;
	}

	const int repeats = std::max(1, static_cast<int>(m_arpRepeatsModel.value()));
	const int total_chord_size = std::max(1, cur_chord_size * static_cast<int>(cnphv.size()));
	// how many notes are in a single chord (multiplied by range)
	const int singleNoteRange = std::max(1, static_cast<int>(cur_chord_size * std::max(1.0f, m_arpRangeModel.value()) * repeats));
	// how many notes are in the final chord
	const int range = std::max(1, arpMode == ArpMode::Sort ? singleNoteRange * static_cast<int>(cnphv.size()) : singleNoteRange);

	if (arpMode == ArpMode::Sort)
	{
		std::sort(cnphv.begin(), cnphv.end(), [](const NotePlayHandle* a, const NotePlayHandle* b)
		{
			return a->key() < b->key();
		});
	}

	// number of frames that every note should be played
	const auto arp_frames = (f_cnt_t)(m_arpTimeModel.value() / 1000.0f * Engine::audioEngine()->outputSampleRate());
	if (arp_frames <= 0)
	{
		return;
	}

	const auto gated_frames = (f_cnt_t)(m_arpGateModel.value() * arp_frames / 100.0f);

	// Humanize: randomly shifts each arp note's onset and length a little, so a
	// perfectly regular repetition gets a more played-by-hand feel. The maximum
	// shift is a quarter of one arp step at 100%, and it never changes the step
	// grid itself (the loop still advances by exactly arp_frames).
	const f_cnt_t humanizeFrames = static_cast<f_cnt_t>(
		std::clamp(m_arpHumanizeModel.value(), 0.0f, 100.0f) * 0.01f * arp_frames * 0.25f);

	// used for calculating remaining frames for arp-note, we have to add
	// arp_frames-1, otherwise the first arp-note will not be setup
	// correctly... -> arp_frames frames silence at the start of every note!
	int cur_frame = (arpMode != ArpMode::Free && !cnphv.isEmpty() ?
						cnphv.first()->totalFramesPlayed() :
						_n->actualPhysicalFrames()) + arp_frames - 1;
	// used for loop
	f_cnt_t frames_processed = (arpMode != ArpMode::Free && !cnphv.isEmpty()) ? cnphv.first()->noteOffset() : _n->noteOffset();

	while( frames_processed < Engine::audioEngine()->framesPerPeriod() )
	{
		const f_cnt_t remaining_frames_for_cur_arp = arp_frames - ( cur_frame % arp_frames );
		// does current arp-note fill whole audio-buffer or is the remaining time just
		// a short bit that we can discard?
		if( remaining_frames_for_cur_arp > Engine::audioEngine()->framesPerPeriod() ||
			_n->frames() - _n->totalFramesPlayed() < arp_frames / 5 )
		{
			// then we don't have to do something!
			break;
		}

		frames_processed += remaining_frames_for_cur_arp;

		// Skip notes randomly
		if (m_arpSkipModel.value() && fastRandInc(100.f) <= m_arpSkipModel.value())
		{
			frames_processed += arp_frames;
			cur_frame += arp_frames;
			continue;
		}

		auto dir = static_cast<ArpDirection>(m_arpDirectionModel.value());

		// Miss notes randomly. We intercept int dir and abuse it
		// after need.  :)
		if (m_arpMissModel.value() && fastRandInc(100.f) <= m_arpMissModel.value())
		{
			dir = ArpDirection::Random;
		}

		int cur_arp_idx = 0;
		// process according to arpeggio-direction...
		if (dir == ArpDirection::Up || dir == ArpDirection::Down)
		{
			cur_arp_idx = (cur_frame / arp_frames) % range;
		}
		else if ((dir == ArpDirection::UpAndDown || dir == ArpDirection::DownAndUp) && range > 1)
		{
			int cycleLength = range * 2 - (2 * repeats);
			if (cycleLength <= 0)
			{
				cycleLength = range;
			}
			cur_arp_idx = (cur_frame / arp_frames) % cycleLength;
			if (cur_arp_idx >= range)
			{
				const int downDiv = std::max(1, range - 1);
				cur_arp_idx = range - (cur_arp_idx % downDiv) - repeats;
			}
		}
		else if( dir == ArpDirection::Random )
		{
			// just pick a random chord-index
			cur_arp_idx = fastRandInc(range);
		}

		// Divide cur_arp_idx with wanted repeats. The repeat feature will not affect random notes.
		cur_arp_idx = static_cast<int>(std::abs(cur_arp_idx) / repeats);

		// Cycle notes
		const int cycleRange = std::max(1, static_cast<int>(range / repeats));
		if( m_arpCycleModel.value() && dir != ArpDirection::Random )
		{
			cur_arp_idx *= static_cast<int>(m_arpCycleModel.value()) + 1;
			cur_arp_idx %= cycleRange;
		}

		// If ArpDirection::Down or ArpDirection::DownAndUp, invert the final range.
		if (dir == ArpDirection::Down || dir == ArpDirection::DownAndUp)
		{
			cur_arp_idx = std::max(0, cycleRange - cur_arp_idx - 1);
		}

		// now calculate final key for our arp-note
		int sub_note_key = 0;
		// The source note this slice is built from: the slice must follow
		// this note's pitch bend / volume / panning curves, its velocity
		// and its clip position. In Free/Sync the source is the triggering
		// note itself; in Sort mode it is the chord note picked below.
		const NotePlayHandle* sourceNote = _n;
		if (arpMode != ArpMode::Sort)
		{
			const int chordIdx = std::clamp(static_cast<int>(std::abs(cur_arp_idx) % cur_chord_size), 0, cur_chord_size - 1);
			sub_note_key = base_note_key + (cur_arp_idx / cur_chord_size) *
							KeysPerOctave + chord_table.chords()[selected_arp][chordIdx];
		}
		else
		{
			const auto octaveDiv = std::div(cur_arp_idx, total_chord_size);
			const int octave = octaveDiv.quot;
			const int numCnphv = std::max(1, static_cast<int>(cnphv.size()));
			const auto arpDiv = std::div(std::abs(octaveDiv.rem), numCnphv);
			const int arpIndex = std::clamp(arpDiv.rem, 0, numCnphv - 1);
			const int chordIndex = std::clamp(arpDiv.quot, 0, cur_chord_size - 1);
			sub_note_key = cnphv[arpIndex]->key()
				+ chord_table.chords()[selected_arp][chordIndex]
				+ octave * KeysPerOctave;
			sourceNote = cnphv[arpIndex];
		}

		// range-checking
		if( sub_note_key >= NumKeys ||
			sub_note_key < 0 ||
			Engine::audioEngine()->criticalXRuns() )
		{
			continue;
		}

		// create new arp-note

		// Humanize only the played note, never the step grid: the onset can move
		// by +/- humanizeFrames and the gate length wobbles by the same amount.
		f_cnt_t noteStart = frames_processed;
		f_cnt_t noteLength = gated_frames;

		// Randomize the velocity (volume) of this arp hit independently of the
		// note's own velocity.
		volume_t arpVolume = sourceNote->getVolume();
		const float velocityRandom = m_arpVelocityRandomModel.value();
		if( velocityRandom > 0.f )
		{
			const float factor = 1.f + fastRand( -velocityRandom, velocityRandom ) * 0.01f;
			arpVolume = static_cast<volume_t>( std::clamp( arpVolume * factor,
				static_cast<float>( MinVolume ), static_cast<float>( MaxVolume ) ) );
		}

		if( humanizeFrames > 0 )
		{
			const int humanizeRange = static_cast<int>( humanizeFrames );
			const int startJitter = fastRandInc( -humanizeRange, humanizeRange );
			const int lengthJitter = fastRandInc( -humanizeRange, humanizeRange );
			noteStart = static_cast<f_cnt_t>( std::max<int64_t>( 0,
				static_cast<int64_t>( frames_processed ) + startJitter ) );
			noteLength = static_cast<f_cnt_t>( std::max<int64_t>( 1,
				static_cast<int64_t>( gated_frames ) + lengthJitter ) );
		}

		// Create the slice from its source note: it carries the source's
		// per-note curves (detuning / volume / panning), its clip position
		// and its clip offset, so each slice keeps bending and changing
		// volume/panning exactly like the source note it came from. The
		// slice is parented to the triggering note, which drives the
		// per-period curve evaluation of all its arp slices.
		auto* subHandle = NotePlayHandleManager::acquire( _n->instrumentTrack(),
							noteStart,
							noteLength,
							Note( TimePos( 0 ), sourceNote->pos(), sub_note_key, arpVolume,
									sourceNote->getPanning(), sourceNote->detuning(), sourceNote->volumeAutomation(),
									sourceNote->panningAutomation() ),
							_n, -1, NotePlayHandle::Origin::Arpeggio );
		subHandle->setSongGlobalParentOffset( sourceNote->songGlobalParentOffset() );
		subHandle->setCurrentDetuning( sourceNote->currentDetuning() );
		subHandle->updateFrequency();
		Engine::audioEngine()->addPlayHandle( subHandle );

		// update counters
		frames_processed += arp_frames;
		cur_frame += arp_frames;
	}
}




void InstrumentFunctionArpeggio::saveSettings( QDomDocument & _doc, QDomElement & _this )
{
	m_arpEnabledModel.saveSettings( _doc, _this, "arp-enabled" );
	m_arpModel.saveSettings( _doc, _this, "arp" );
	m_arpRangeModel.saveSettings( _doc, _this, "arprange" );
	m_arpRepeatsModel.saveSettings( _doc, _this, "arprepeats" );
	m_arpCycleModel.saveSettings( _doc, _this, "arpcycle" );
	m_arpSkipModel.saveSettings( _doc, _this, "arpskip" );
	m_arpMissModel.saveSettings( _doc, _this, "arpmiss" );
	m_arpTimeModel.saveSettings( _doc, _this, "arptime" );
	m_arpGateModel.saveSettings( _doc, _this, "arpgate" );
	m_arpHumanizeModel.saveSettings( _doc, _this, "arphumanize" );
	m_arpVelocityRandomModel.saveSettings( _doc, _this, "arpvelrand" );
	m_arpDirectionModel.saveSettings( _doc, _this, "arpdir" );
	m_arpModeModel.saveSettings( _doc, _this, "arpmode" );
}




void InstrumentFunctionArpeggio::loadSettings( const QDomElement & _this )
{
	m_arpEnabledModel.loadSettings( _this, "arp-enabled" );
	m_arpModel.loadSettings( _this, "arp" );
	m_arpRangeModel.loadSettings( _this, "arprange" );
	m_arpRepeatsModel.loadSettings( _this, "arprepeats" );
	m_arpCycleModel.loadSettings( _this, "arpcycle" );
	m_arpSkipModel.loadSettings( _this, "arpskip" );
	m_arpMissModel.loadSettings( _this, "arpmiss" );
	m_arpTimeModel.loadSettings( _this, "arptime" );
	m_arpGateModel.loadSettings( _this, "arpgate" );
	m_arpHumanizeModel.loadSettings( _this, "arphumanize" );
	m_arpVelocityRandomModel.loadSettings( _this, "arpvelrand" );
	m_arpDirectionModel.loadSettings( _this, "arpdir" );
	m_arpModeModel.loadSettings( _this, "arpmode" );
}


} // namespace lmms

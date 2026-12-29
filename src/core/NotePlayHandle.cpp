/*
 * NotePlayHandle.cpp - implementation of class NotePlayHandle which manages
 *                      playback of a single note by an instrument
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

#include "NotePlayHandle.h"

#include "AudioEngine.h"
#include "DetuningHelper.h"
#include "InstrumentSoundShaping.h"
#include "InstrumentTrack.h"
#include "Instrument.h"
#include "Song.h"
#include "VolumeHelper.h"
#include "PanningHelper.h"
#include "lmms_math.h"

#include <set>

namespace lmms
{

NotePlayHandle::BaseDetuning::BaseDetuning( DetuningHelper *detuning ) :
	m_value( detuning ? detuning->automationClip()->valueAt( 0 ) : 0 )
{
}






NotePlayHandle::NotePlayHandle( InstrumentTrack* instrumentTrack,
								const f_cnt_t _offset,
								const f_cnt_t _frames,
								const Note& n,
								NotePlayHandle *parent,
								int midiEventChannel,
								Origin origin ) :
	PlayHandle( PlayHandle::Type::NotePlayHandle, _offset ),
	Note(n),
	m_pluginData( nullptr ),
	m_instrumentTrack( instrumentTrack ),
	m_frames( 0 ),
	m_totalFramesPlayed( 0 ),
	m_actualPhysicalFrames( 0 ),
	m_framesBeforeRelease( 0 ),
	m_releaseFramesToDo( 0 ),
	m_releaseFramesDone( 0 ),
	m_subNotes(),
	m_released( false ),
	m_forceFinished( false ),
	m_releaseStarted( false ),
	m_hasMidiNote( false ),
	m_hasParent( parent != nullptr  ),
	m_parent( parent ),
	m_hadChildren( false ),
	m_muted( false ),
	m_patternTrack( nullptr ),
	m_origTempo( Engine::getSong()->getTempo() ),
	m_origBaseNote( instrumentTrack ? instrumentTrack->baseNote() : DefaultKey ),
	m_frequency( 0 ),
	m_unpitchedFrequency( 0 ),
	m_baseDetuning( nullptr ),
	m_songGlobalParentOffset( 0 ),
	m_midiChannel( midiEventChannel >= 0 ? midiEventChannel : (instrumentTrack && instrumentTrack->midiPort() ? instrumentTrack->midiPort()->realOutputChannel() : 0) ),
	m_origin( origin ),
	m_frequencyNeedsUpdate( false )
{
	lock();
	if( hasParent() == false )
	{
		m_baseDetuning = new BaseDetuning(detuning().get());
		if (m_instrumentTrack)
		{
			m_instrumentTrack->m_processHandles.push_back( this );
			m_instrumentTrack->enforcePolyphonyLimit( m_instrumentTrack->maxPolyphony() );
		}
	}
	else
	{
		if( m_origin == Origin::Arpeggio )
		{
			// Arpeggio slices are built from a source note (in Sort mode a
			// different note than the parent) and must follow that source
			// note's pitch bend, so each slice owns its detuning value
			// instead of aliasing the parent's. Note-stacking children keep
			// sharing the parent's value, as before.
			m_baseDetuning = new BaseDetuning( detuning().get() );
		}
		else
		{
			m_baseDetuning = parent->m_baseDetuning;
		}

		parent->lock();
		parent->m_subNotes.push_back( this );
		parent->m_hadChildren = true;
		parent->unlock();

		m_patternTrack = parent->m_patternTrack;

		parent->setUsesBuffer( false );
	}

	updateFrequency();

	m_previousVolume = getVolume();

	// Velocity randomization is decided once per note, so the note-on and all
	// later key-pressure updates use the same velocity.
	if( m_instrumentTrack )
	{
		const float randomPercent = m_instrumentTrack->m_velocityRandomModel.value();
		if( randomPercent > 0.f )
		{
			m_velocityRandomFactor = std::max( 0.f,
				1.f + fastRand( -randomPercent, randomPercent ) * 0.01f );
		}

		// Drive the user-configured note-triggered mappings of this track
		// once per played note (not again for arpeggio/chord children), no
		// MIDI port needed. Velocity follows the sensitivity/random-shaped
		// note volume, so the mapping tracks what is actually heard.
		if( !hasParent() )
		{
			using MTT = InstrumentTrack::MappingTriggerType;
			m_instrumentTrack->applyVelocityMappings(
				velocityScaledVolume() / static_cast<float>( MaxVolume ),
				MTT::NoteVelocity );
			m_instrumentTrack->applyVelocityMappings(
				( static_cast<float>( getPanning() ) - PanningLeft )
					/ static_cast<float>( PanningRight - PanningLeft ),
				MTT::NotePanning );
			m_instrumentTrack->applyVelocityMappings(
				static_cast<float>( key() ) / static_cast<float>( NumKeys - 1 ),
				MTT::NoteKey );
			m_instrumentTrack->applyVelocityMappings(
				static_cast<float>( length() ) / static_cast<float>( TimePos::ticksPerBar() ),
				MTT::NoteLength );
			m_instrumentTrack->applyVelocityMappings(
				( currentDetuning() + MaxDetuning ) / ( 2.0f * MaxDetuning ),
				MTT::NoteDetuning );

			// Per-note overrides for MIDI-sourced mappings (CC, pitch bend,
			// channel pressure) drawn in the piano roll. A note without a
			// stored value keeps following the live MIDI source.
			std::set<std::pair<int, int>> appliedMidiTriggers;
			for( const auto& [key, value] : triggerValues() )
			{
				const auto tt = InstrumentTrack::triggerTypeFromStorageKey( key );
				const int cc = InstrumentTrack::triggerControllerFromStorageKey( key );
				if( !appliedMidiTriggers.emplace( static_cast<int>( tt ), cc ).second )
				{
					continue;
				}
				m_instrumentTrack->applyVelocityMappings( value, tt, 0, cc );
			}
		}
	}
	
	setFrames( _frames );

	// inform attached components about new MIDI note (used for recording in Piano Roll)
	if( m_origin == Origin::MidiInput && m_instrumentTrack )
	{
		m_instrumentTrack->midiNoteOn( *this );
	}

	if (m_instrumentTrack && m_instrumentTrack->instrument() && m_instrumentTrack->instrument()->isSingleStreamed())
	{
		setUsesBuffer( false );
	}

	if (instrumentTrack)
	{
		setAudioBusHandle(instrumentTrack->audioBusHandle());
	}

	unlock();
}


NotePlayHandle::~NotePlayHandle()
{
	lock();
	noteOff( 0 );

	if( hasParent() == false )
	{
		delete m_baseDetuning;
		if( m_instrumentTrack )
		{
			m_instrumentTrack->m_processHandles.removeAll( this );
		}
	}
	else if( m_parent )
	{
		if( m_origin == Origin::Arpeggio )
		{
			delete m_baseDetuning;
			m_baseDetuning = nullptr;
		}

		m_parent->lock();
		m_parent->m_subNotes.removeOne( this );
		m_parent->unlock();
	}

	if( m_pluginData != nullptr && m_instrumentTrack )
	{
		m_instrumentTrack->deleteNotePluginData( this );
	}

	if( m_instrumentTrack && m_instrumentTrack->m_notes[key()] == this )
	{
		m_instrumentTrack->m_notes[key()] = nullptr;
	}

	m_subNotes.clear();

	if( buffer() ) releaseBuffer();

	unlock();
}




void NotePlayHandle::setVolume( volume_t _volume )
{
	Note::setVolume( _volume );

	if (!m_instrumentTrack || !m_instrumentTrack->midiPort()) { return; }

	const int baseVelocity = m_instrumentTrack->midiPort()->baseVelocity();

	m_instrumentTrack->processOutEvent( MidiEvent( MidiKeyPressure, midiChannel(), midiKey(), midiVelocity( baseVelocity ) ) );
}




void NotePlayHandle::setPanning( panning_t panning )
{
	Note::setPanning( panning );
}




int NotePlayHandle::midiKey() const
{
	if (!instrumentTrack()) { return key(); }
	return key() - m_origBaseNote + instrumentTrack()->baseNote();
}




float NotePlayHandle::velocityScaledVolume( float rawVolume ) const
{
	float volume = rawVolume;

	if( m_instrumentTrack )
	{
		// Sensitivity blends the note volume toward the neutral (default)
		// volume: 0 ignores the piano-roll velocity, negative inverts it.
		const float sensitivity = m_instrumentTrack->m_velocitySensitivityModel.value() * 0.01f;
		if( sensitivity != 0.f )
		{
			const float neutral = static_cast<float>( DefaultVolume );
			volume = neutral + ( volume - neutral ) * sensitivity;
		}
	}

	volume *= m_velocityRandomFactor;

	return std::clamp( volume, static_cast<float>( MinVolume ), static_cast<float>( MaxVolume ) );
}




float NotePlayHandle::velocityScaledVolume() const
{
	return velocityScaledVolume( static_cast<float>( getVolume() ) );
}




int NotePlayHandle::midiVelocity( int midiBaseVelocity ) const
{
	const int velocity = static_cast<int>( std::lround(
		velocityScaledVolume() * midiBaseVelocity / static_cast<float>( DefaultVolume ) ) );

	return std::clamp( velocity, 0, MidiMaxVelocity );
}




void NotePlayHandle::play( SampleFrame* _working_buffer )
{
	if (m_muted || !m_instrumentTrack)
	{
		return;
	}

	// if the note offset falls over to next period, then don't start playback yet
	if( offset() >= Engine::audioEngine()->framesPerPeriod() )
	{
		setOffset( offset() - Engine::audioEngine()->framesPerPeriod() );
		return;
	}

	lock();

	if( m_forceFinished )
	{
		unlock();
		return;
	}

	// Don't play the note if it falls outside of the user defined key range
	// TODO: handle the range check by Microtuner, and if the key becomes "not mapped", save the current frequency
	// so that the note release can finish playing using a valid frequency instead of a 1 Hz placeholder
	if (key() < m_instrumentTrack->m_firstKeyModel.value() ||
		key() > m_instrumentTrack->m_lastKeyModel.value())
	{
		// Release the note in case it started playing before going out of range
		noteOff(0);
		// Exit if the note did not start playing before going out of range (i.e. there is no need to play release)
		if (m_totalFramesPlayed == 0)
		{
			unlock();
			return;
		}
	}

	/* It is possible for NotePlayHandle::noteOff to be called before NotePlayHandle::play,
	 * which results in a note-on message being sent without a subsequent note-off message.
	 * Therefore, we check here whether the note has already been released before sending
	 * the note-on message. */
	if( !m_released
		&& m_totalFramesPlayed == 0 && !m_hasMidiNote
		&& ( hasParent() || ! m_instrumentTrack->isArpeggioEnabled() ) )
	{
		m_hasMidiNote = true;

		const int baseVelocity = m_instrumentTrack->midiPort()->baseVelocity();

		// send MidiNoteOn event
		m_instrumentTrack->processOutEvent(
			MidiEvent( MidiNoteOn, midiChannel(), midiKey(), midiVelocity( baseVelocity ) ),
			TimePos::fromFrames( offset(), Engine::framesPerTick() ),
			offset() );
	}

	if( m_frequencyNeedsUpdate )
	{
		updateFrequency();
	}

	// number of frames that can be played this period
	f_cnt_t framesThisPeriod = m_totalFramesPlayed == 0
		? Engine::audioEngine()->framesPerPeriod() - offset()
		: Engine::audioEngine()->framesPerPeriod();

	// check if we start release during this period
	if( m_released == false &&
		instrumentTrack()->isSustainPedalPressed() == false &&
		m_totalFramesPlayed + framesThisPeriod > m_frames )
	{
		f_cnt_t relOffset = 0;
		if( m_totalFramesPlayed == 0 )
		{
			relOffset = m_frames + offset();
		}
		else if( m_frames > m_totalFramesPlayed )
		{
			relOffset = m_frames - m_totalFramesPlayed;
		}
		noteOff( relOffset );
	}

	// under some circumstances we're called even if there's nothing to play
	// therefore do an additional check which fixes crash e.g. when
	// decreasing release of an instrument-track while the note is active
	if( framesLeft() > 0 )
	{
		// play note!
		m_instrumentTrack->playNote( this, _working_buffer );
	}

	if( m_released && (!instrumentTrack()->isSustainPedalPressed() ||
		m_releaseStarted) )
	{
		m_releaseStarted = true;

		f_cnt_t todo = framesThisPeriod;

		// if this note is base-note for arpeggio, always set
		// m_releaseFramesToDo to bigger value than m_releaseFramesDone
		// because we do not allow NotePlayHandle::isFinished() to be true
		// until all sub-notes are completely played and no new ones
		// are inserted by arpAndChordsTabWidget::processNote()
		if( ! m_subNotes.isEmpty() )
		{
			m_releaseFramesToDo = m_releaseFramesDone + 2 * Engine::audioEngine()->framesPerPeriod();
		}
		// look whether we have frames left to be done before release
		if( m_framesBeforeRelease )
		{
			// yes, then look whether these samples can be played
			// within one audio-buffer
			if( m_framesBeforeRelease <= framesThisPeriod )
			{
				// yes, then we did less releaseFramesDone
				todo -= m_framesBeforeRelease;
				m_framesBeforeRelease = 0;
			}
			else
			{
				// no, then just decrease framesBeforeRelease
				// and wait for next loop... (we're not in
				// release-phase yet)
				todo = 0;
				m_framesBeforeRelease -= framesThisPeriod;
			}
		}
		// look whether we're in release-phase
		if( todo && m_releaseFramesDone < m_releaseFramesToDo )
		{
			// check whether we have to do more frames in current
			// loop than left in current loop
			if( m_releaseFramesToDo - m_releaseFramesDone >= todo )
			{
				// yes, then increase number of release-frames
				// done
				m_releaseFramesDone += todo;
			}
			else
			{
				// no, we did all in this loop!
				m_releaseFramesDone = m_releaseFramesToDo;
			}
		}
	}

	// update internal data
	m_totalFramesPlayed += framesThisPeriod;
	m_actualPhysicalFrames += framesThisPeriod;
	unlock();
}




f_cnt_t NotePlayHandle::framesLeft() const
{
	if( m_forceFinished || !instrumentTrack() )
	{
		return 0;
	}
	if( instrumentTrack()->isSustainPedalPressed() )
	{
		return 4 * Engine::audioEngine()->framesPerPeriod();
	}
	else if( m_released && actualReleaseFramesToDo() == 0 )
	{
		return m_framesBeforeRelease;
	}
	else if( m_released )
	{
		const f_cnt_t totalRelease = m_framesBeforeRelease + m_releaseFramesToDo;
		return ( m_releaseFramesDone >= totalRelease ) ? 0 : ( totalRelease - m_releaseFramesDone );
	}
	const f_cnt_t total = m_frames + actualReleaseFramesToDo();
	return ( m_totalFramesPlayed >= total ) ? 0 : ( total - m_totalFramesPlayed );
}




f_cnt_t NotePlayHandle::framesLeftForCurrentPeriod() const
{
	if( m_totalFramesPlayed == 0 )
	{
		return std::min(framesLeft(), Engine::audioEngine()->framesPerPeriod() - offset());
	}
	return std::min(framesLeft(), Engine::audioEngine()->framesPerPeriod());
}




bool NotePlayHandle::isFromTrack( const Track * _track ) const
{
	return m_instrumentTrack == _track || m_patternTrack == _track;
}




void NotePlayHandle::forceFinish()
{
	lock();
	m_forceFinished = true;
	m_released = true;
	m_framesBeforeRelease = 0;
	m_releaseFramesToDo = 0;
	m_releaseFramesDone = 0;

	if( m_hasMidiNote )
	{
		m_hasMidiNote = false;

		// send MidiNoteOff event
		m_instrumentTrack->processOutEvent(
				MidiEvent( MidiNoteOff, midiChannel(), midiKey(), 0 ),
				TimePos::fromFrames( 0, Engine::framesPerTick() ),
				0 );
	}

	for( NotePlayHandle* n : m_subNotes )
	{
		n->forceFinish();
	}
	unlock();
}




void NotePlayHandle::forceRelease()
{
	noteOff( 0 );
	m_released = true;
	m_framesBeforeRelease = 0;
	m_releaseFramesToDo = std::min<f_cnt_t>(m_releaseFramesToDo, 128);
	for( NotePlayHandle* n : m_subNotes )
	{
		// Sub-notes are separate play handles and may be processed by another
		// audio worker in parallel. The lock only serialises that short
		// in-memory traversal; it is never held by the GUI outside
		// requestChangeInModel(), so it cannot block on a non-audio thread.
		n->lock();
		n->forceRelease();
		n->unlock();
	}
}


void NotePlayHandle::noteOff( const f_cnt_t _s )
{
	if( m_released )
	{
		return;
	}
	m_released = true;

	// first note-off all sub-notes. They are separate play handles and can be
	// processed by another audio worker in parallel; the lock covers only this
	// short in-memory call (see PlayHandle::lock()).
	for( NotePlayHandle * n : m_subNotes )
	{
		n->lock();
		n->noteOff( _s );
		n->unlock();
	}

	// then set some variables indicating release-state
	m_framesBeforeRelease = _s;
	m_releaseFramesToDo = std::max<f_cnt_t>(0, actualReleaseFramesToDo());

	if( m_hasMidiNote && m_instrumentTrack )
	{
		m_hasMidiNote = false;

		// send MidiNoteOff event
		m_instrumentTrack->processOutEvent(
				MidiEvent( MidiNoteOff, midiChannel(), midiKey(), 0 ),
				TimePos::fromFrames( _s, Engine::framesPerTick() ),
				_s );
	}

	// inform attached components about MIDI finished (used for recording in Piano Roll)
	if (instrumentTrack() && !instrumentTrack()->isSustainPedalPressed())
	{
		if( m_origin == Origin::MidiInput && m_instrumentTrack )
		{
			setLength( TimePos( static_cast<f_cnt_t>( totalFramesPlayed() / Engine::framesPerTick() ) ) );
			m_instrumentTrack->midiNoteOff( *this );
		}
	}
}




f_cnt_t NotePlayHandle::actualReleaseFramesToDo() const
{
	return m_instrumentTrack ? m_instrumentTrack->m_soundShaping.releaseFrames() : 0;
}




void NotePlayHandle::setFrames( const f_cnt_t _frames )
{
	m_frames = _frames;
	if( m_frames == 0 && m_instrumentTrack )
	{
		m_frames = m_instrumentTrack->beatLen( this );
	}
	m_origFrames = m_frames;
}




float NotePlayHandle::volumeLevel( const f_cnt_t _frame )
{
	return m_instrumentTrack ? m_instrumentTrack->m_soundShaping.volumeLevel( this, _frame ) : 0.0f;
}




void NotePlayHandle::mute()
{
	// mute all sub-notes
	for (const auto& subNote : m_subNotes)
	{
		subNote->mute();
	}
	m_muted = true;
}




int NotePlayHandle::index() const
{
	const PlayHandleList & playHandles = Engine::audioEngine()->playHandles();
	int idx = 0;
	for (const auto& playHandle : playHandles)
	{
		const auto nph = dynamic_cast<const NotePlayHandle*>(playHandle);
		if( nph == nullptr || nph->m_instrumentTrack != m_instrumentTrack || nph->isReleased() || nph->hasParent() )
		{
			continue;
		}
		if( nph == this )
		{
			return idx;
		}
		++idx;
	}
	return -1;
}




ConstNotePlayHandleList NotePlayHandle::nphsOfInstrumentTrack( const InstrumentTrack * _it, bool _all_ph )
{
	const PlayHandleList & playHandles = Engine::audioEngine()->playHandles();
	ConstNotePlayHandleList cnphv;

	for (const auto& playHandle : playHandles)
	{
		const auto nph = dynamic_cast<const NotePlayHandle*>(playHandle);
		if( nph != nullptr && nph->m_instrumentTrack == _it && ( ( nph->isReleased() == false && nph->hasParent() == false ) || _all_ph == true ) )
		{
			cnphv.push_back( nph );
		}
	}
	return cnphv;
}




bool NotePlayHandle::operator==( const NotePlayHandle & _nph ) const
{
	return length() == _nph.length() &&
			pos() == _nph.pos() &&
			key() == _nph.key() &&
			getVolume() == _nph.getVolume() &&
			getPanning() == _nph.getPanning() &&
			m_instrumentTrack == _nph.m_instrumentTrack &&
			m_frames == _nph.m_frames &&
			offset() == _nph.offset() &&
			m_totalFramesPlayed == _nph.m_totalFramesPlayed &&
			m_released == _nph.m_released &&
			m_hasParent == _nph.m_hasParent &&
			m_origBaseNote == _nph.m_origBaseNote &&
			m_muted == _nph.m_muted &&
			m_midiChannel == _nph.m_midiChannel &&
			m_origin == _nph.m_origin;
}




void NotePlayHandle::updateFrequency()
{
	if (!m_instrumentTrack || !m_baseDetuning) { return; }
	int masterPitch = m_instrumentTrack->m_useMasterPitchModel.value() ? Engine::getSong()->masterPitch() : 0;
	int baseNote = m_instrumentTrack->baseNoteModel()->value();
	float detune = m_baseDetuning->value();
	float instrumentPitch = m_instrumentTrack->pitchModel()->value();

	if (m_instrumentTrack->m_microtuner.enabled())
	{
		// custom key mapping and scale: get frequency from the microtuner
		const auto transposedKey = key() + masterPitch;

		if (m_instrumentTrack->isKeyMapped(transposedKey))
		{
			const auto frequency = m_instrumentTrack->m_microtuner.keyToFreq(transposedKey, baseNote);
			m_frequency = frequency * std::exp2((detune + instrumentPitch / 100.0f) / 12.f);
			m_unpitchedFrequency = frequency * std::exp2(detune / 12.f);
		}
		else
		{
			m_frequency = m_unpitchedFrequency = 0;
		}
	}
	else
	{
		// default key mapping and 12-TET frequency computation with default 440 Hz base note frequency
		const float pitch = (key() - baseNote + masterPitch + detune) / 12.0f;
		m_frequency = DefaultBaseFreq * std::exp2(pitch + instrumentPitch / (100 * 12.0f));
		m_unpitchedFrequency = DefaultBaseFreq * std::exp2(pitch);
	}

	NotePlayHandleList subs;
	lock();
	subs = m_subNotes;
	unlock();
	for (auto it : subs)
	{
		it->updateFrequency();
	}
}




void NotePlayHandle::processTimePos(const TimePos& time, float pitchValue, bool isRecording)
{
	// Arpeggio slices follow the pitch bend of the source note they were
	// built from (their own helper, pos and clip offset), evaluated at the
	// same song time. Note-stacking children are not recursed into: they
	// share this note's detuning object (see updateFrequency()).
	NotePlayHandleList subs;
	lock();
	subs = m_subNotes;
	unlock();
	for (auto* sub : subs)
	{
		if( sub->origin() == Origin::Arpeggio )
		{
			sub->processTimePos( time, pitchValue, false );
		}
	}

	if (!detuning() || time < songGlobalParentOffset() + pos()) { return; }

	if (isRecording && m_origin == Origin::MidiInput)
	{
		detuning()->automationClip()->recordValue(time - songGlobalParentOffset() - pos(), pitchValue / 100);
	}
	else
	{
		const float v = detuning()->automationClip()->valueAt(time - songGlobalParentOffset() - pos());
		if (!approximatelyEqual(v, m_baseDetuning->value()))
		{
			m_baseDetuning->setValue(v);
			updateFrequency();
		}
	}
}




void NotePlayHandle::processVolumePos( const TimePos& time )
{
	// Arpeggio slices follow their source note's volume curve live (see
	// processTimePos()); stacking children keep their spawn-time volume.
	NotePlayHandleList subs;
	lock();
	subs = m_subNotes;
	unlock();
	for (auto* sub : subs)
	{
		if( sub->origin() == Origin::Arpeggio )
		{
			sub->processVolumePos( time );
		}
	}

	if ( !volumeAutomation() || time < songGlobalParentOffset() + pos() ) { return; }

	// Remember where this buffer starts, so the gain can be ramped across it.
	m_previousVolume = getVolume();

	const float curve = volumeAutomation()->automationClip()->valueAt( time - songGlobalParentOffset() - pos() );
	const volume_t newVolume = std::clamp( curve,
		static_cast<float>( MinVolume ), static_cast<float>( MaxVolume ) );

	if ( !approximatelyEqual( newVolume, getVolume() ) )
	{
		// Update the audio-path volume only (the virtual override would send a
		// MIDI event on every change).
		Note::setVolume( newVolume );

		// Forward the change as MIDI key pressure, throttled so a dense curve
		// does not flood the MIDI output. MIDI velocity is also taken at note-on.
		if ( m_instrumentTrack && m_instrumentTrack->midiPort() && ++m_volumeMidiThrottle >= 4 )
		{
			m_volumeMidiThrottle = 0;
			const int baseVelocity = m_instrumentTrack->midiPort()->baseVelocity();
			m_instrumentTrack->processOutEvent(
				MidiEvent( MidiKeyPressure, midiChannel(), midiKey(), midiVelocity( baseVelocity ) ) );
		}
	}
}




void NotePlayHandle::processPanningPos( const TimePos& time )
{
	// Arpeggio slices follow their source note's panning curve live (see
	// processTimePos()); stacking children keep their spawn-time panning.
	NotePlayHandleList subs;
	lock();
	subs = m_subNotes;
	unlock();
	for (auto* sub : subs)
	{
		if( sub->origin() == Origin::Arpeggio )
		{
			sub->processPanningPos( time );
		}
	}

	if ( !panningAutomation() || time < songGlobalParentOffset() + pos() ) { return; }

	const float curve = panningAutomation()->automationClip()->valueAt( time - songGlobalParentOffset() - pos() );
	const auto newPanning = static_cast<panning_t>( qBound(
		static_cast<int>( PanningLeft ),
		static_cast<int>( std::lround( curve ) ),
		static_cast<int>( PanningRight ) ) );

	if ( newPanning != getPanning() )
	{
		// Update the audio-path panning only; MIDI panning is taken at note-on.
		Note::setPanning( newPanning );
	}
}




void NotePlayHandle::resize( const bpm_t _new_tempo )
{
	if (origin() == Origin::MidiInput ||
		(origin() == Origin::NoteStacking && m_parent->origin() == Origin::MidiInput))
	{
		// Don't resize notes from MIDI input - they should continue to play
		// until the key is released, and their large duration can cause
		// overflows in this method.
		return;
	}

	double completed = m_totalFramesPlayed / (double) m_frames;
	double new_frames = m_origFrames * m_origTempo / (double) _new_tempo;
	m_frames = (f_cnt_t)new_frames;
	m_totalFramesPlayed = (f_cnt_t)( completed * new_frames );

	for (const auto& subNote : m_subNotes)
	{
		subNote->resize(_new_tempo);
	}
}


NotePlayHandle ** NotePlayHandleManager::s_available;
QReadWriteLock NotePlayHandleManager::s_mutex;
std::atomic_int NotePlayHandleManager::s_availableIndex;
int NotePlayHandleManager::s_size;


void NotePlayHandleManager::init()
{
	s_available = new NotePlayHandle*[INITIAL_NPH_CACHE];

	auto n = static_cast<NotePlayHandle *>(std::malloc(sizeof(NotePlayHandle) * INITIAL_NPH_CACHE));

	for( int i=0; i < INITIAL_NPH_CACHE; ++i )
	{
		s_available[ i ] = n;
		++n;
	}
	s_availableIndex = INITIAL_NPH_CACHE - 1;
	s_size = INITIAL_NPH_CACHE;
}


NotePlayHandle * NotePlayHandleManager::acquire( InstrumentTrack* instrumentTrack,
				const f_cnt_t offset,
				const f_cnt_t frames,
				const Note& noteToPlay,
				NotePlayHandle* parent,
				int midiEventChannel,
				NotePlayHandle::Origin origin )
{
	// TODO: use some lockless data structures
	s_mutex.lockForWrite();
	if (s_availableIndex < 0) { extend(NPH_CACHE_INCREMENT); }
	NotePlayHandle * nph = s_available[s_availableIndex--];
	s_mutex.unlock();

	new( (void*)nph ) NotePlayHandle( instrumentTrack, offset, frames, noteToPlay, parent, midiEventChannel, origin );
	return nph;
}


void NotePlayHandleManager::release( NotePlayHandle * nph )
{
	nph->NotePlayHandle::~NotePlayHandle();
	s_mutex.lockForRead();
	s_available[++s_availableIndex] = nph;
	s_mutex.unlock();
}


void NotePlayHandleManager::extend( int c )
{
	s_size += c;
	auto tmp = new NotePlayHandle*[s_size];
	delete[] s_available;
	s_available = tmp;

	auto n = static_cast<NotePlayHandle *>(std::malloc(sizeof(NotePlayHandle) * c));

	for( int i=0; i < c; ++i )
	{
		s_available[++s_availableIndex] = n;
		++n;
	}
}

void NotePlayHandleManager::free()
{
	delete[] s_available;
}


} // namespace lmms

/*
 * InstrumentTrack.cpp - implementation of InstrumentTrack class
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
#include "InstrumentTrack.h"

#include <chrono>
#include <map>
#include <vector>

#include "AudioEngine.h"
#include "AutomationClip.h"
#include "DetuningHelper.h"
#include "PanningHelper.h"
#include "VolumeHelper.h"
#include "ConfigManager.h"
#include "ControllerConnection.h"
#include "AudioBusHandle.h"
#include "DataFile.h"
#include "Effect.h"
#include "EffectChain.h"
#include "GuiApplication.h"
#include "Mixer.h"
#include "InstrumentTrackView.h"
#include "Instrument.h"
#include "Keymap.h"
#include "MidiClient.h"
#include "MidiClip.h"
#include "MixHelpers.h"
#include "lmms_math.h"
#include "PatternStore.h"
#include "PatternTrack.h"
#include "PianoRoll.h"
#include "Pitch.h"
#include "ProjectJournal.h"
#include "Song.h"

namespace lmms
{


InstrumentTrack::InstrumentTrack(TrackContainer* tc) :
	Track(Track::Type::Instrument, tc),
	MidiEventProcessor(),
	m_midiPort(tr("unnamed_track"), Engine::audioEngine()->midiClient(), this, this),
	m_notes(),
	m_sustainPedalPressed(false),
	m_silentBuffersProcessed(false),
	m_previewMode(false),
	m_baseNoteModel(0, 0, NumKeys - 1, this, tr("Base note")),
	m_firstKeyModel(0, 0, NumKeys - 1, this, tr("First note")),
	m_lastKeyModel(0, 0, NumKeys - 1, this, tr("Last note")),
	m_hasAutoMidiDev(false),
	m_volumeModel(DefaultVolume, MinVolume, MaxVolume, 0.1f, this, tr("Volume")),
	m_panningModel(DefaultPanning, PanningLeft, PanningRight, 0.1f, this, tr("Panning")),
	m_audioBusHandle(tr("unnamed_track"), true, &m_volumeModel, &m_panningModel, &m_mutedModel),
	m_pitchModel(0, MinPitchDefault, MaxPitchDefault, 0.001f, this, tr("Pitch")),
	m_pitchRangeModel(1, 1, 60, this, tr("Pitch range")),
	m_swingModel(-1.0f, -1.0f, 100.0f, 0.1f, this, tr("Swing")),
	m_velocitySensitivityModel(100.0f, -100.0f, 100.0f, 1.0f, this, tr("Velocity sensitivity")),
	m_velocityRandomModel(0.0f, 0.0f, 100.0f, 1.0f, this, tr("Velocity randomization")),
	m_humanizeTimingModel(0.0f, 0.0f, 100.0f, 1.0f, this, tr("Humanize timing")),
	m_humanizeVelocityModel(0.0f, 0.0f, 100.0f, 1.0f, this, tr("Humanize velocity")),
	m_humanizeLengthModel(0.0f, 0.0f, 100.0f, 1.0f, this, tr("Humanize length")),
	m_humanizeReferenceModel(this, tr("Humanize reference")),
	m_mixerChannelModel(0, 0, 0, this, tr("Mixer channel")),
	m_midiGroupModel(0, 0, 16, this, tr("MIDI Group")),
	m_maxPolyphonyModel(16, 0, 64, this, tr("Max polyphony")),
	m_useMasterPitchModel(true, this, tr("Master pitch")),
	m_instrument(nullptr),
	m_soundShaping(this),
	m_arpeggio(this),
	m_noteStacking(this),
	m_piano(this),
	m_microtuner()
{
	m_pitchModel.setCenterValue( 0 );
	m_pitchModel.setStrictStepSize(false);
	m_panningModel.setCenterValue( DefaultPanning );
	m_baseNoteModel.setInitValue( DefaultKey );
	m_firstKeyModel.setInitValue(0);
	m_lastKeyModel.setInitValue(NumKeys - 1);

	m_humanizeReferenceModel.addItem(tr("Grid"));
	m_humanizeReferenceModel.addItem(tr("Swing"));
	m_humanizeReferenceModel.addItem(tr("Triplet"));

	m_mixerChannelModel.setRange( 0, Engine::mixer()->numChannels()-1, 1);

	for( int i = 0; i < NumKeys; ++i )
	{
		m_notes[i] = nullptr;
		m_runningMidiNotes[i].store( 0, std::memory_order_relaxed );
	}


	// Initialize the m_midiCCEnabled variable, but it's actually going to be connected
	// to a LedButton
	m_midiCCEnable = std::make_unique<BoolModel>(false, nullptr, tr("Enable/Disable MIDI CC"));

	// Initialize the MIDI CC controller models and connect them to the method that processes
	// the midi cc events
	for (int i = 0; i < MidiControllerCount; ++i)
	{
		m_midiCCModel[i] = std::make_unique<FloatModel>(0.0f, 0.0f, 127.0f, 1.0f,
			nullptr, tr("CC Controller %1").arg(i));

		connect(m_midiCCModel[i].get(), &FloatModel::dataChanged,
			this, [this, i]{ processCCEvent(i); }, Qt::DirectConnection);
	}

	setName( tr( "Default preset" ) );

	connect(&m_baseNoteModel, SIGNAL(dataChanged()), this, SLOT(updateBaseNote()), Qt::DirectConnection);
	connect(&m_pitchModel, SIGNAL(dataChanged()), this, SLOT(updatePitch()), Qt::DirectConnection);
	connect(&m_pitchRangeModel, SIGNAL(dataChanged()), this, SLOT(updatePitchRange()), Qt::DirectConnection);
	connect(&m_mixerChannelModel, SIGNAL(dataChanged()), this, SLOT(updateMixerChannel()), Qt::DirectConnection);
	connect(&m_maxPolyphonyModel, SIGNAL(dataChanged()), this, SLOT(updatePolyphony()), Qt::DirectConnection);

	autoAssignMidiDevice(true);
}



bool InstrumentTrack::keyRangeImport() const
{
	return m_microtuner.enabled() && m_microtuner.keyRangeImport();
}


bool InstrumentTrack::isKeyMapped(int key) const
{
	if (key < firstKey() || key > lastKey()) {return false;}
	if (!m_microtuner.enabled()) {return true;}

	Song *song = Engine::getSong();
	if (!song) {return false;}

	return song->getKeymap(m_microtuner.currentKeymap())->getDegree(key) != -1;
}


int InstrumentTrack::firstKey() const
{
	if (keyRangeImport())
	{
		return Engine::getSong()->getKeymap(m_microtuner.currentKeymap())->getFirstKey();
	}
	else
	{
		return m_firstKeyModel.value();
	}
}


int InstrumentTrack::lastKey() const
{
	if (keyRangeImport())
	{
		return Engine::getSong()->getKeymap(m_microtuner.currentKeymap())->getLastKey();
	}
	else
	{
		return m_lastKeyModel.value();
	}
}


int InstrumentTrack::baseNote() const
{
	int mp = m_useMasterPitchModel.value() ? Engine::getSong()->masterPitch() : 0;

	if (keyRangeImport())
	{
		return Engine::getSong()->getKeymap(m_microtuner.currentKeymap())->getBaseKey() - mp;
	}
	else
	{
		return m_baseNoteModel.value() - mp;
	}
}


float InstrumentTrack::baseFreq() const
{
	if (m_microtuner.enabled())
	{
		return Engine::getSong()->getKeymap(m_microtuner.currentKeymap())->getBaseFreq();
	}
	else
	{
		return DefaultBaseFreq;
	}
}



InstrumentTrack::~InstrumentTrack()
{
	// De-assign midi device
	if (s_autoAssignedTrack == this)
	{
		if (m_hasAutoMidiDev)
		{
			autoAssignMidiDevice(false);
		}
		s_autoAssignedTrack = nullptr;
	}

	// kill all running notes and the iph
	silenceAllNotes( true );

	// now we're safe deleting the instrument. Clear the pointer first: if a
	// bug ever destroys the track twice, the second pass must not free the
	// same instrument again (the resulting invalid virtual call killed v15.9).
	if( m_instrument )
	{
		Instrument* instrument = m_instrument;
		m_instrument = nullptr;
		delete instrument;
	}
}




namespace
{
//! Measures and smooths the share of an audio period spent in a scope.
struct TrackLoadMeasurement
{
	std::atomic<float>& load;
	std::chrono::steady_clock::time_point start;
	float periodSeconds;

	~TrackLoadMeasurement()
	{
		if ( periodSeconds <= 0.0f ) { return; }
		const float elapsed = std::chrono::duration<float>(
			std::chrono::steady_clock::now() - start ).count();
		const float ratio = elapsed / periodSeconds;
		const float old = load.load( std::memory_order_relaxed );
		load.store( old * 0.85f + ratio * 0.15f, std::memory_order_relaxed );
	}
};
} // namespace




void InstrumentTrack::processAudioBuffer( SampleFrame* buf, const f_cnt_t frames, NotePlayHandle* n )
{
	const auto* audioEngine = Engine::audioEngine();
	const float periodSeconds = audioEngine && audioEngine->outputSampleRate() > 0
		? static_cast<float>( audioEngine->framesPerPeriod() ) / static_cast<float>( audioEngine->outputSampleRate() )
		: 0.0f;
	TrackLoadMeasurement loadMeasurement{ m_cpuLoad, std::chrono::steady_clock::now(), periodSeconds };

	// we must not play the sound if this InstrumentTrack is muted...
	if( isMuted() || ( Engine::getSong()->playMode() != Song::PlayMode::MidiClip &&
				n && n->isPatternTrackMuted() ) || ! m_instrument )
	{
		return;
	}

	// Test for silent input data if instrument provides a single stream only (i.e. driven by InstrumentPlayHandle)
	// We could do that in all other cases as well but the overhead for silence test is bigger than
	// what we potentially save. While playing a note, a NotePlayHandle-driven instrument will produce sound in
	// 99 of 100 cases so that test would be a waste of time.
	if (m_instrument->isSingleStreamed() && MixHelpers::isSilent(buf, frames))
	{
		// at least pass one silent buffer to allow
		if( m_silentBuffersProcessed )
		{
			// skip further processing
			return;
		}
		m_silentBuffersProcessed = true;
	}
	else
	{
		m_silentBuffersProcessed = false;
	}

	// get volume knob data
	static const float DefaultVolumeRatio = 1.0f / DefaultVolume;
	/*ValueBuffer * volBuf = m_volumeModel.valueBuffer();
	float v_scale = volBuf
		? 1.0f
		: getVolume() * DefaultVolumeRatio;*/

	// instruments using instrument-play-handles will call this method
	// without any knowledge about notes, so they pass NULL for n, which
	// is no problem for us since we just bypass the envelopes+LFOs
	if (!m_instrument->isSingleStreamed() && n != nullptr)
	{
		const f_cnt_t offset = n->noteOffset();
		m_soundShaping.processAudioBuffer( buf + offset, frames - offset, n );
		// Ramp the gain from the value at the start of the buffer to the new
		// one, so a per-note automation curve does not step at buffer
		// boundaries (which is audible as crackle on fast curves).
		// Velocity sensitivity and randomization shape the gain of internal
		// instruments too, not just the MIDI velocity.
		const float endVol = n->velocityScaledVolume() * DefaultVolumeRatio;
		const float startVol = n->velocityScaledVolume( n->previousVolume() ) * DefaultVolumeRatio;
		const panning_t pan = std::clamp(n->getPanning(), PanningLeft, PanningRight);
		const StereoVolumeVector panVol = panningToVolumeVector( pan, 1.0f );
		const f_cnt_t framesToPlay = frames - offset;
		for( f_cnt_t f = offset; f < frames; ++f )
		{
			const float mix = framesToPlay > 0
				? static_cast<float>( f - offset ) / static_cast<float>( framesToPlay )
				: 1.0f;
			const float vol = startVol + ( endVol - startVol ) * mix;
			buf[f][0] *= panVol.vol[0] * vol;
			buf[f][1] *= panVol.vol[1] * vol;
		}
		n->setPreviousVolume( n->getVolume() );
	}
}




MidiEvent InstrumentTrack::applyMasterKey( const MidiEvent& event )
{
	MidiEvent copy( event );
	switch( event.type() )
	{
		case MidiNoteOn:
		case MidiNoteOff:
		case MidiKeyPressure:
			copy.setKey( masterKey( event.key() ) );
			break;
		default:
			break;
	}
	return copy;
}




void InstrumentTrack::processCCEvent(int controller)
{
	// Does nothing if the LED is disabled
	if (!m_midiCCEnable->value()) { return; }

	auto channel = static_cast<uint8_t>(midiPort()->realOutputChannel());
	auto cc = static_cast<uint16_t>(controller);
	auto value = static_cast<uint16_t>(m_midiCCModel[controller]->value());

	// Process the MIDI CC event as an input event but with source set to Internal
	// so we can know LMMS generated the event, not a controller, and can process it during
	// the project export
	processInEvent(MidiEvent(MidiControlChange, channel, cc, value, nullptr, MidiEvent::Source::Internal));
}




void InstrumentTrack::processInEvent( const MidiEvent& event, const TimePos& time, f_cnt_t offset )
{
	if (Engine::getSong()->isExporting() && event.source() == MidiEvent::Source::External)
	{
		return;
	}

	static thread_local bool s_inProcessInEventBroadcast = false;
	if( m_midiGroupModel.value() > 0 && !s_inProcessInEventBroadcast )
	{
		s_inProcessInEventBroadcast = true;
		std::vector<TrackContainer*> containers;
		if( Engine::getSong() ) { containers.push_back( Engine::getSong() ); }
		if( Engine::patternStore() ) { containers.push_back( Engine::patternStore() ); }
		for( auto tc : containers )
		{
			for( Track* t : tc->tracks() )
			{
				if( t != this && t->type() == Track::Type::Instrument && !t->isMuted() )
				{
					auto it = static_cast<InstrumentTrack*>( t );
					if( it->midiGroupModel()->value() == m_midiGroupModel.value() )
					{
						it->processInEvent( event, time, offset );
					}
				}
			}
		}
		s_inProcessInEventBroadcast = false;
	}

	bool eventHandled = false;

	switch( event.type() )
	{
		// we don't send MidiNoteOn, MidiNoteOff and MidiKeyPressure
		// events to instrument as NotePlayHandle will send them on its
		// own
		case MidiNoteOn:
			if( event.velocity() > 0 )
			{
				// play a note only if it is not already playing and if it is within configured bounds
				if (m_notes[event.key()] == nullptr && event.key() >= firstKey() && event.key() <= lastKey())
				{
					NotePlayHandle* nph =
						NotePlayHandleManager::acquire(
								this, offset,
								std::numeric_limits<f_cnt_t>::max() / 2,
								Note(TimePos(), Engine::getSong()->getPlayPos(Engine::getSong()->playMode()),
										event.key(), event.volume(midiPort()->baseVelocity())),
								nullptr, event.channel(),
								NotePlayHandle::Origin::MidiInput);
					m_notes[event.key()] = nph;
					if( ! Engine::audioEngine()->addPlayHandle( nph ) )
					{
						m_notes[event.key()] = nullptr;
					}
				}
				eventHandled = true;
				break;
			}

		case MidiNoteOff:
			if( m_notes[event.key()] != nullptr )
			{
				// do actual note off and remove internal reference to NotePlayHandle (which itself will
				// be deleted later automatically)
				Engine::audioEngine()->requestChangeInModel();
				m_notes[event.key()]->noteOff( offset );
				if (isSustainPedalPressed() &&
					m_notes[event.key()]->origin() ==
					NotePlayHandle::Origin::MidiInput)
				{
					m_sustainedNotes << m_notes[event.key()];
				}
				m_notes[event.key()] = nullptr;
				Engine::audioEngine()->doneChangeInModel();
			}
			eventHandled = true;
			break;

		case MidiKeyPressure:
			if( m_notes[event.key()] != nullptr )
			{
				// setVolume() calls processOutEvent() with MidiKeyPressure so the
				// attached instrument will receive the event as well
				m_notes[event.key()]->setVolume( event.volume( midiPort()->baseVelocity() ) );
			}
			eventHandled = true;
			break;

		case MidiPitchBend:
			// updatePitch() is connected to m_pitchModel::dataChanged() which will send out
			// MidiPitchBend events
			m_pitchModel.setValue( m_pitchModel.minValue() + event.pitchBend() * m_pitchModel.range() / MidiMaxPitchBend );
			applyVelocityMappings(
				std::clamp( static_cast<float>( event.pitchBend() ) / static_cast<float>( MidiMaxPitchBend ), 0.0f, 1.0f ),
				MappingTriggerType::PitchBend, event.channel() + 1 );
			break;

		case MidiChannelPressure:
			applyVelocityMappings(
				std::clamp( static_cast<float>( event.channelPressure() ) / 127.0f, 0.0f, 1.0f ),
				MappingTriggerType::ChannelPressure, event.channel() + 1 );
			break;

		case MidiControlChange:
			if( event.controllerNumber() == MidiControllerSustain )
			{
				if( event.controllerValue() > MidiMaxControllerValue/2 )
				{
					m_sustainPedalPressed = true;
				}
				else if (isSustainPedalPressed())
				{
					for (NotePlayHandle* nph : m_sustainedNotes)
					{
						if (nph && nph->isReleased())
						{
							if( nph->origin() ==
								NotePlayHandle::Origin::MidiInput)
							{
								nph->setLength(
									TimePos( static_cast<f_cnt_t>(
									nph->totalFramesPlayed() /
									Engine::framesPerTick() ) ) );
								midiNoteOff( *nph );
							}
						}
					}
					m_sustainedNotes.clear();
					m_sustainPedalPressed = false;
				}
			}
			if( event.controllerNumber() == MidiControllerAllSoundOff ||
				event.controllerNumber() == MidiControllerAllNotesOff ||
				event.controllerNumber() == MidiControllerOmniOn ||
				event.controllerNumber() == MidiControllerOmniOff ||
				event.controllerNumber() == MidiControllerMonoOn ||
				event.controllerNumber() == MidiControllerPolyOn )
			{
				silenceAllNotes();
			}
			// Drive MIDI CC mappings (the MIDI CC rack sends internal CC
			// events through here too, so its knobs can be mapping sources).
			applyVelocityMappings(
				std::clamp( static_cast<float>( event.controllerValue() ) / 127.0f, 0.0f, 1.0f ),
				MappingTriggerType::MidiCC, event.channel() + 1, event.controllerNumber() );
			break;

		case MidiMetaEvent:
			// handle special cases such as note panning
			switch( event.metaEvent() )
			{
				case MidiNotePanning:
					if( m_notes[event.key()] != nullptr )
					{
						eventHandled = true;
						m_notes[event.key()]->setPanning( event.panning() );
					}
					break;
				default:
					qWarning( "InstrumentTrack: unhandled MIDI meta event: %i", event.metaEvent() );
					break;
			}
			break;

		default:
			break;
	}

	// If the event wasn't handled, check if there's a loaded instrument and if so send the
	// event to it. If it returns false means the instrument didn't handle the event, so we trigger a warning.
	if (eventHandled == false && !(instrument() && instrument()->handleMidiEvent(event, time, offset)))
	{
		qWarning("InstrumentTrack: unhandled MIDI event %d", event.type());
	}

}




void InstrumentTrack::processOutEvent( const MidiEvent& event, const TimePos& time, f_cnt_t offset )
{
	// do nothing if we do not have an instrument instance (e.g. when loading settings)
	if( m_instrument == nullptr )
	{
		return;
	}

	const MidiEvent transposedEvent = applyMasterKey( event );
	const int key = transposedEvent.key();

	// If we have a selected output midi channel between 1-16, we will use that channel to handle the midi event.
	// But if our selected midi output channel is 0 ("--"), we will use the event channel instead.
	const auto handleEventOutputChannel = midiPort()->outputChannel() == 0
		? event.channel()
		: midiPort()->realOutputChannel();

	switch( event.type() )
	{
		case MidiNoteOn:
			m_piano.setKeyState( event.key(), true );	// event.key() = original key

			if( key >= 0 && key < NumKeys )
			{
				const int previous = m_runningMidiNotes[key].fetch_add( 1, std::memory_order_relaxed );
				if( previous > 0 )
				{
					m_instrument->handleMidiEvent( MidiEvent( MidiNoteOff, handleEventOutputChannel, key, 0 ), time, offset );
				}
				m_instrument->handleMidiEvent( MidiEvent( MidiNoteOn, handleEventOutputChannel, key, event.velocity() ), time, offset );

			}
			emit newNote();
			break;

		case MidiNoteOff:
			m_piano.setKeyState( event.key(), false );	// event.key() = original key

			if( key >= 0 && key < NumKeys )
			{
				// Decrement without going below zero: a stray note-off must not
				// poison the counter for later note-ons.
				int previous = m_runningMidiNotes[key].load( std::memory_order_relaxed );
				while( previous > 0
					&& !m_runningMidiNotes[key].compare_exchange_weak( previous, previous - 1,
						std::memory_order_relaxed ) )
				{
				}
				if( previous <= 1 )
				{
					m_instrument->handleMidiEvent( MidiEvent( MidiNoteOff, handleEventOutputChannel, key, 0 ), time, offset );
				}
			}
			emit endNote();
			break;

		default:
			m_instrument->handleMidiEvent( transposedEvent, time, offset );
			break;
	}

	// if appropriate, midi-port does further routing
	m_midiPort.processOutEvent( event, time );
}




void InstrumentTrack::silenceAllNotes( bool removeIPH )
{
	Engine::audioEngine()->requestChangeInModel();
	// Reset the note bookkeeping at a safe point: the audio thread holds the
	// change lock while processing, so this cannot race with processOutEvent.
	for( int i = 0; i < NumKeys; ++i )
	{
		m_notes[i] = nullptr;
		m_runningMidiNotes[i].store( 0, std::memory_order_relaxed );
	}

	// invalidate all NotePlayHandles and PresetPreviewHandles linked to this track
	m_processHandles.clear();

	auto flags = PlayHandle::Type::NotePlayHandle | PlayHandle::Type::PresetPreviewHandle;
	if( removeIPH )
	{
		flags |= PlayHandle::Type::InstrumentPlayHandle;
	}
	Engine::audioEngine()->removePlayHandlesOfTypes( this, flags );
	Engine::audioEngine()->doneChangeInModel();
}




f_cnt_t InstrumentTrack::beatLen( NotePlayHandle * _n ) const
{
	if( m_instrument != nullptr )
	{
		const f_cnt_t len = m_instrument->beatLen( _n );
		if( len > 0 )
		{
			return len;
		}
	}
	return m_soundShaping.envFrames();
}




void InstrumentTrack::playNote( NotePlayHandle* n, SampleFrame* workingBuffer )
{
	// Note: under certain circumstances the working buffer is a nullptr.
	// These cases are triggered in PlayHandle::doProcessing when the play method is called with a nullptr.
	// TODO: Find out if we can skip processing at a higher level if the buffer is nullptr.

	// arpeggio- and chord-widget has to do its work -> adding sub-notes
	// for chords/arpeggios
	m_noteStacking.processNote( n );
	m_arpeggio.processNote( n );

	if( n->isMasterNote() == false && m_instrument != nullptr )
	{
		// all is done, so now lets play the note!
		m_instrument->playNote( n, workingBuffer );

		// This is effectively the same as checking if workingBuffer is not a nullptr.
		// Calling processAudioBuffer with a nullptr leads to crashes. Hence the check.
		if (n->usesBuffer())
		{
			const f_cnt_t frames = n->framesLeftForCurrentPeriod();
			const f_cnt_t offset = n->noteOffset();
			processAudioBuffer(workingBuffer, frames + offset, n);
		}
	}
}




QString InstrumentTrack::instrumentName() const
{
	if( m_instrument != nullptr )
	{
		return m_instrument->displayName();
	}
	return QString();
}




void InstrumentTrack::deleteNotePluginData( NotePlayHandle* n )
{
	if( m_instrument != nullptr )
	{
		m_instrument->deleteNotePluginData( n );
	}
}




void InstrumentTrack::setName(const QString& new_name)
{
	Track::setName(new_name);
	m_midiPort.setName(name());
	m_audioBusHandle.setName(name());
}






void InstrumentTrack::updateBaseNote()
{
	Engine::audioEngine()->requestChangeInModel();
	for (const auto& processHandle : m_processHandles)
	{
		processHandle->setFrequencyUpdate();
	}
	Engine::audioEngine()->doneChangeInModel();
}




void InstrumentTrack::updatePitch()
{
	updateBaseNote();

	processOutEvent( MidiEvent( MidiPitchBend, midiPort()->realOutputChannel(), midiPitch() ) );
}




void InstrumentTrack::updatePitchRange()
{
	const int r = m_pitchRangeModel.value();
	m_pitchModel.setRange( MinPitchDefault * r, MaxPitchDefault * r, 0.001f );

	processOutEvent( MidiEvent( MidiControlChange, midiPort()->realOutputChannel(),
								MidiControllerRegisteredParameterNumberLSB, MidiPitchBendSensitivityRPN & 0x7F ) );
	processOutEvent( MidiEvent( MidiControlChange, midiPort()->realOutputChannel(),
								MidiControllerRegisteredParameterNumberMSB, ( MidiPitchBendSensitivityRPN >> 8 ) & 0x7F ) );
	processOutEvent( MidiEvent( MidiControlChange, midiPort()->realOutputChannel(), MidiControllerDataEntry, midiPitchRange() ) );
}




void InstrumentTrack::updateMixerChannel()
{
	m_audioBusHandle.setNextMixerChannel(m_mixerChannelModel.value());
}




void InstrumentTrack::updatePolyphony()
{
	enforcePolyphonyLimit( m_maxPolyphonyModel.value() );
}




void InstrumentTrack::enforcePolyphonyLimit( int maxVoices )
{
	if( maxVoices <= 0 ) { return; }

	// First, prune handles that are already finished or null
	for( auto it = m_processHandles.begin(); it != m_processHandles.end(); )
	{
		if( !(*it) || (*it)->isFinished() )
		{
			it = m_processHandles.erase( it );
		}
		else
		{
			++it;
		}
	}

	while( m_processHandles.size() > static_cast<qsizetype>(maxVoices) )
	{
		NotePlayHandle* oldest = m_processHandles.front();
		m_processHandles.pop_front();
		if( oldest )
		{
			if( oldest->midiKey() >= 0 && oldest->midiKey() < NumKeys && m_notes[oldest->midiKey()] == oldest )
			{
				m_notes[oldest->midiKey()] = nullptr;
			}
			oldest->forceFinish();
		}
	}
}




int InstrumentTrack::masterKey( int _midi_key ) const
{

	int key = baseNote();
	return std::clamp(_midi_key - (key - DefaultKey), 0, NumKeys);
}




void InstrumentTrack::removeMidiPortNode( DataFile & _dataFile )
{
	QDomNodeList n = _dataFile.elementsByTagName( "midiport" );
	n.item( 0 ).parentNode().removeChild( n.item( 0 ) );
}




bool InstrumentTrack::play( const TimePos & _start, const f_cnt_t _frames,
							const f_cnt_t _offset, int _clip_num )
{
	if( ! m_instrument || ! tryLock() )
	{
		return false;
	}
	const float frames_per_tick = Engine::framesPerTick();

	clipVector clips;
	class PatternTrack * pattern_track = nullptr;
	if( _clip_num >= 0 )
	{
		Clip * clip = getClip( _clip_num );
		clips.push_back( clip );
		if (trackContainer() == Engine::patternStore())
		{
			pattern_track = PatternTrack::findPatternTrack(_clip_num);
		}
	}
	else
	{
		getClipsInRange( clips, _start, _start + static_cast<int>(
					_frames / frames_per_tick ) );
	}

	// Handle automation: detuning
	for (const auto& processHandle : m_processHandles)
	{
		processHandle->processTimePos(
			_start, m_pitchModel.value(), gui::getGUI() && gui::getGUI()->pianoRoll()->isRecording());
		processHandle->processVolumePos( _start );
		processHandle->processPanningPos( _start );
	}

	if ( clips.size() == 0 )
	{
		unlock();
		return false;
	}

	bool played_a_note = false;	// will be return variable

	// Swing: off-16th notes inside each beat are delayed by up to
	// half a 16th step (swing = 100% gives a dotted-8th feel)
	tick_t swingDelayTicks = 0;
	tick_t swingSlotTicks = 0;
	// Per-track swing override wins over the global song swing; -1 inherits.
	float swingAmount = m_swingModel.value();
	if( swingAmount < 0.0f )
	{
		swingAmount = Engine::getSong() ? Engine::getSong()->swingModel().value() : 0.0f;
	}
	if( swingAmount > 0.0f )
	{
		auto* song = Engine::getSong();
		if( song )
		{
			const TimeSig sig( song->getTimeSigModel() );
			const tick_t ticksPerBeat = TimePos::ticksPerBar( sig ) / std::max( 1, sig.numerator() );
			swingSlotTicks = ticksPerBeat / 4;
			if( swingSlotTicks > 0 )
			{
				swingDelayTicks = static_cast<tick_t>( swingAmount * swingSlotTicks * 0.5f + 0.5f );
			}
		}
	}

	// Track-level humanization: timing (relative to a chosen reference),
	// velocity and length. Timing can only delay a note, so a negative jitter
	// is treated as "no delay".
	const float humanizeTiming = std::clamp(m_humanizeTimingModel.value(), 0.0f, 100.0f);
	const float humanizeVelocity = std::clamp(m_humanizeVelocityModel.value(), 0.0f, 100.0f);
	const float humanizeLength = std::clamp(m_humanizeLengthModel.value(), 0.0f, 100.0f);
	const int humanizeReference = m_humanizeReferenceModel.value();
	tick_t humanizeIntervalTicks = TimePos::ticksPerBar() / std::max( 1, TimePos::stepsPerBar() );
	if( humanizeReference == 1 && swingSlotTicks > 0 )
	{
		humanizeIntervalTicks = swingSlotTicks * 2;
	}
	else if( humanizeReference == 2 && Engine::getSong() )
	{
		const TimeSig sig( Engine::getSong()->getTimeSigModel() );
		humanizeIntervalTicks = TimePos::ticksPerBar( sig ) / std::max( 1, sig.numerator() ) / 3;
	}
	const int maxTimingJitter = static_cast<int>( humanizeTiming * 0.01f * humanizeIntervalTicks );
	const int maxVelocityJitter = static_cast<int>( humanizeVelocity * 0.01f * ( MaxVolume - MinVolume ) );

	for (const auto& clip : clips)
	{
		auto c = dynamic_cast<MidiClip*>(clip);
		// everything which is not a MIDI clip won't be played
		// A MIDI clip playing in the Piano Roll window will always play
		if (c == nullptr || (Engine::getSong()->playMode() != Song::PlayMode::MidiClip && clip->isMuted()))
		{
			continue;
		}
		TimePos cur_start = _start;
		if( _clip_num < 0 )
		{
			cur_start -= c->startPosition() + c->startTimeOffset();
		}

		// Independent loop length per track (Orion-style polyrhythms)
		if ( c->length() > 0 && cur_start >= c->length() )
		{
			cur_start = cur_start % c->length();
		}

		// get all notes from the given clip...
		const NoteVector & notes = c->notes();
		// ...and set our index to zero
		auto nit = notes.begin();

		// very effective algorithm for playing notes that are
		// posated within the current sample-frame

		if( cur_start > 0 )
		{
			// skip notes which end before start-bar
			while( nit != notes.end() && ( *nit )->endPos() < cur_start )
			{
				++nit;
			}
		}

		while (nit != notes.end() && (*nit)->pos() < c->length() - c->startTimeOffset())
		{
			const auto currentNote = *nit;
			// Apply swing to the trigger position: notes on the off-16ths
			// of each beat (relative to the song grid) are played late.
			tick_t swungPosTicks = currentNote->pos().getTicks();
			if( swingDelayTicks > 0 )
			{
				const tick_t absPosTicks = swungPosTicks
					+ c->startPosition().getTicks() + c->startTimeOffset().getTicks();
				const tick_t ticksPerBeat = swingSlotTicks * 4;
				const tick_t withinBeat = absPosTicks % ticksPerBeat;
				const tick_t slot = withinBeat / swingSlotTicks;
				if( ( slot & 1 ) != 0 )
				{
					swungPosTicks += swingDelayTicks;
				}
			}
			const bool midNoteTrigger = (cur_start == -c->startTimeOffset()
				&& (*nit)->pos() < cur_start && (*nit)->endPos() > cur_start);
			const bool shouldTrigger = (swungPosTicks == cur_start.getTicks() || midNoteTrigger);

			if (!shouldTrigger)
			{
				++nit;
				continue;
			}

			// Calculate the overlap of the note over the clip end.
			const auto noteOverlap = std::max(0, currentNote->endPos() - (c->length() - c->startTimeOffset()));
			// If the note is a Step Note, frames will be 0 so the NotePlayHandle
			// plays for the whole length of the sample
			// Grid triggers keep the note's full written length even when swing
			// delayed the onset (otherwise notes shorter than the swing delay
			// would get a negative duration and go silent). Mid-note catch-up
			// triggers keep the remaining tail only.
			const auto durationTicks = midNoteTrigger && swungPosTicks != cur_start.getTicks()
				? currentNote->endPos().getTicks() - cur_start.getTicks()
				: currentNote->endPos().getTicks() - currentNote->pos().getTicks();
			const auto noteFrames = currentNote->type() == Note::Type::Step
				? 0
				: (durationTicks - noteOverlap) * frames_per_tick;

			// Apply the humanization to a copy, leaving the stored note intact.
			Note humanizedNote( *currentNote );
			if( maxVelocityJitter > 0 )
			{
				humanizedNote.setVolume( std::clamp(
					currentNote->getVolume() + fastRandInc( -maxVelocityJitter, maxVelocityJitter ),
					static_cast<float>( MinVolume ), static_cast<float>( MaxVolume ) ) );
			}

			f_cnt_t humanizedFrames = noteFrames;
			if( humanizeLength > 0.0f && noteFrames > 0 )
			{
				const int lengthJitter = static_cast<int>( noteFrames * humanizeLength * 0.01f );
				humanizedFrames = std::max<f_cnt_t>( 1,
					noteFrames + fastRandInc( -lengthJitter, lengthJitter ) );
			}

			f_cnt_t humanizedOffset = _offset;
			if( maxTimingJitter > 0 )
			{
				const int timingJitter = fastRandInc( -maxTimingJitter, maxTimingJitter );
				if( timingJitter > 0 )
				{
					humanizedOffset = std::min<f_cnt_t>( _frames > 0 ? _frames - 1 : 0,
						_offset + static_cast<f_cnt_t>( timingJitter * frames_per_tick ) );
				}
			}

			NotePlayHandle* notePlayHandle = NotePlayHandleManager::acquire(this, humanizedOffset, humanizedFrames, humanizedNote);
			notePlayHandle->setPatternTrack(pattern_track);
			// are we playing global song?
			if( _clip_num < 0 )
			{
				// then set song-global offset of clip in order to
				// properly perform the note detuning
				notePlayHandle->setSongGlobalParentOffset( c->startPosition() + c->startTimeOffset());
			}
			else if( c->length() > 0 )
			{
				// Clips played by index (Pattern Editor / clip preview) loop
				// on their own length via cur_start. Anchor the detuning
				// lookup to the start of the current loop iteration so
				// per-note pitch-bend curves keep applying on every pass
				// instead of freezing once the playhead passes the clip end.
				notePlayHandle->setSongGlobalParentOffset(
					TimePos(_start.getTicks() - cur_start.getTicks()));
			}

			Engine::audioEngine()->addPlayHandle( notePlayHandle );

			static thread_local bool s_inMidiGroupPlayBroadcast = false;
			if( m_midiGroupModel.value() > 0 && !s_inMidiGroupPlayBroadcast )
			{
				s_inMidiGroupPlayBroadcast = true;
				std::vector<TrackContainer*> containers;
				if( Engine::getSong() ) { containers.push_back( Engine::getSong() ); }
				if( Engine::patternStore() ) { containers.push_back( Engine::patternStore() ); }
				for( auto tc : containers )
				{
					for( Track* t : tc->tracks() )
					{
						if( t != this && t->type() == Track::Type::Instrument && !t->isMuted() )
						{
							auto it = static_cast<InstrumentTrack*>( t );
							if( it->midiGroupModel()->value() == m_midiGroupModel.value() && it->instrument() != nullptr )
							{
								NotePlayHandle* peerHandle = NotePlayHandleManager::acquire(it, _offset, noteFrames, *currentNote);
								peerHandle->setPatternTrack(pattern_track);
								if( _clip_num < 0 )
								{
									peerHandle->setSongGlobalParentOffset( c->startPosition() + c->startTimeOffset());
								}
								else if( c->length() > 0 )
								{
									peerHandle->setSongGlobalParentOffset(
										TimePos(_start.getTicks() - cur_start.getTicks()));
								}
								Engine::audioEngine()->addPlayHandle( peerHandle );
							}
						}
					}
				}
				s_inMidiGroupPlayBroadcast = false;
			}

			played_a_note = true;
			++nit;
		}
	}
	unlock();
	return played_a_note;
}




Clip* InstrumentTrack::createClip(const TimePos & pos)
{
	auto p = new MidiClip(this);
	p->movePosition(pos);
	return p;
}




gui::TrackView* InstrumentTrack::createView( gui::TrackContainerView* tcv )
{
	return new gui::InstrumentTrackView( this, tcv );
}




void InstrumentTrack::applyVelocityMappings( float normalizedValue, MappingTriggerType triggerType,
	int midiChannel, int midiController )
{
	if( m_velocityMappings.empty() )
	{
		return;
	}

	auto* journal = Engine::projectJournal();
	if( journal == nullptr )
	{
		return;
	}

	const float value = std::clamp( normalizedValue, 0.0f, 1.0f );

	// Resolve targets once and sum the contributions of every matching
	// mapping: the first matching mapping sets the base (its minValue), and
	// each matching mapping (including the first) adds its scaled range, so
	// several sources can drive one control additively.
	bool anyMatch = false;
	std::vector<std::pair<AutomatableModel*, float>> targets;
	for( auto& mapping : m_velocityMappings )
	{
		if( !mapping.enabled || mapping.targetId == 0
			|| mapping.triggerType != triggerType )
		{
			continue;
		}

		// For MIDI triggers, the channel (1-16, 0 = any) and controller
		// number must match too.
		if( triggerType == MappingTriggerType::MidiCC )
		{
			if( mapping.midiChannel != 0 && midiChannel != 0
				&& mapping.midiChannel != midiChannel )
			{
				continue;
			}
			if( mapping.midiController != midiController )
			{
				continue;
			}
		}
		else if( triggerType == MappingTriggerType::PitchBend
			|| triggerType == MappingTriggerType::ChannelPressure )
		{
			if( mapping.midiChannel != 0 && midiChannel != 0
				&& mapping.midiChannel != midiChannel )
			{
				continue;
			}
		}

		auto* model = velocityMappingTargetModel( mapping );
		if( model == nullptr )
		{
			continue;
		}

		// Remember the resolved id so saving writes the canonical one.
		if( mapping.targetIsSavedId )
		{
			mapping.targetId = model->id();
			mapping.targetIsSavedId = false;
		}

		const float t = mapping.invert ? 1.0f - value : value;
		const float contribution = ( mapping.maxValue - mapping.minValue ) * t;

		auto it = std::find_if( targets.begin(), targets.end(),
			[model]( const auto& entry ) { return entry.first == model; } );
		if( it == targets.end() )
		{
			// First source: its minValue is the base of the sum.
			targets.emplace_back( model, mapping.minValue + contribution );
		}
		else
		{
			it->second += contribution;
		}
		anyMatch = true;
	}

	if( !anyMatch )
	{
		return;
	}

	for( auto& [model, result] : targets )
	{
		model->setValue( std::clamp( result, model->minValue<float>(), model->maxValue<float>() ) );
	}
}




AutomatableModel* InstrumentTrack::velocityMappingTargetModel( const VelocityMapping& mapping ) const
{
	auto* journal = Engine::projectJournal();
	if( journal == nullptr )
	{
		return nullptr;
	}

	if( !mapping.targetIsSavedId )
	{
		return dynamic_cast<AutomatableModel*>(
			journal->journallingObject( mapping.targetId ) );
	}

	// The stored id comes from a project file: the live object may carry
	// the id with or without the MSB marker depending on how it was loaded.
	for( const auto id : { mapping.targetId,
		ProjectJournal::idFromSave( mapping.targetId ),
		ProjectJournal::idToSave( mapping.targetId ) } )
	{
		if( auto* model = dynamic_cast<AutomatableModel*>(
			journal->journallingObject( id ) ) )
		{
			return model;
		}
	}
	return nullptr;
}




void InstrumentTrack::resolveVelocityMappingTargets()
{
	for( auto& mapping : m_velocityMappings )
	{
		if( !mapping.targetIsSavedId ) { continue; }
		if( auto* model = velocityMappingTargetModel( mapping ) )
		{
			mapping.targetId = model->id();
			mapping.targetIsSavedId = false;
			// Make sure the next save writes this model's journal id even
			// when it would otherwise be stored as a plain attribute,
			// which cannot carry an id and would break the mapping.
			model->setSaveJournalId( true );
		}
	}
}




void InstrumentTrack::applyVelocityMappings( int velocity )
{
	applyVelocityMappings( std::clamp( velocity / 127.0f, 0.0f, 1.0f ),
		MappingTriggerType::NoteVelocity );
}




int InstrumentTrack::noteTriggerStorageKey( MappingTriggerType triggerType,
	int midiController )
{
	// kind*1024 + controller keeps the three MIDI-sourced triggers in
	// disjoint ranges and decodable without extra state.
	switch( triggerType )
	{
	case MappingTriggerType::MidiCC:
		return std::clamp( midiController, 0, 127 );
	case MappingTriggerType::PitchBend:
		return 1024;
	case MappingTriggerType::ChannelPressure:
		return 2048;
	default:
		return -1;
	}
}




InstrumentTrack::MappingTriggerType InstrumentTrack::triggerTypeFromStorageKey( int key )
{
	if( key >= 2048 ) { return MappingTriggerType::ChannelPressure; }
	if( key >= 1024 ) { return MappingTriggerType::PitchBend; }
	return MappingTriggerType::MidiCC;
}




int InstrumentTrack::triggerControllerFromStorageKey( int key )
{
	return key >= 1024 ? 0 : std::clamp( key, 0, 127 );
}




MidiClip* InstrumentTrack::bakeArpeggio( const MidiClip* sourceClip )
{
	if( sourceClip == nullptr || m_instrument == nullptr
		|| !m_arpeggio.m_arpEnabledModel.value() )
	{
		return nullptr;
	}

	const auto& chordTable = InstrumentFunctionNoteStacking::ChordTable::getInstance();
	const int selectedArp = m_arpeggio.m_arpModel.value();
	if( selectedArp < 0 || selectedArp >= static_cast<int>( chordTable.chords().size() ) )
	{
		return nullptr;
	}
	const auto& chord = chordTable.chords()[selectedArp];
	const int chordSize = chord.size();
	if( chordSize <= 0 )
	{
		return nullptr;
	}

	const int repeats = std::max( 1, static_cast<int>( m_arpeggio.m_arpRepeatsModel.value() ) );
	const int range = std::max( 1, static_cast<int>( m_arpeggio.m_arpRangeModel.value() ) );
	const int sequenceLength = std::max( 1, chordSize * range * repeats );
	const int cycleSteps = std::max( 0, static_cast<int>( m_arpeggio.m_arpCycleModel.value() ) );
	const float skipRate = m_arpeggio.m_arpSkipModel.value();
	const float missRate = m_arpeggio.m_arpMissModel.value();
	const int humanize = std::clamp( static_cast<int>( m_arpeggio.m_arpHumanizeModel.value() ), 0, 100 );
	const int velocityRandom = std::clamp( static_cast<int>( m_arpeggio.m_arpVelocityRandomModel.value() ), 0, 100 );

	const bpm_t bpm = Engine::getSong()->getTempo();
	const tick_t stepTicks = std::max<tick_t>( 1,
		static_cast<tick_t>( m_arpeggio.m_arpTimeModel.value() * bpm / 1250.0 ) );
	const tick_t gateTicks = std::max<tick_t>( 1,
		static_cast<tick_t>( m_arpeggio.m_arpGateModel.value() * stepTicks / 100.0 ) );
	const int humanizeTicks = humanize * stepTicks / 400;

	// New instrument track with a copy of this track's instrument. The audio
	// thread must not run while the instrument of the new track is being
	// created/replaced, otherwise a note can reach a half-destroyed object.
	InstrumentTrack* newTrack = nullptr;
	{
		const auto changes = Engine::audioEngine()->requestChangesGuard();
		newTrack = dynamic_cast<InstrumentTrack*>(
			Track::create( Track::Type::Instrument, trackContainer() ) );
		if( newTrack == nullptr )
		{
			return nullptr;
		}

		// Copy the whole instrument setup (instrument, effects, arp/stacking,
		// sound shaping, volume/pan, ...). Preset mode skips the MIDI port, and
		// the mixer routing / velocity mappings stay with the original track.
		QDomDocument doc;
		QDomElement settings = doc.createElement( "instrumenttrack" );
		saveTrackSpecificSettings( doc, settings, true );
		for( QDomElement child = settings.firstChildElement(); !child.isNull(); )
		{
			const QDomElement next = child.nextSiblingElement();
			if( child.nodeName() == "velocitymappings" )
			{
				settings.removeChild( child );
			}
			child = next;
		}
		settings.removeAttribute( "mixch" );
		settings.removeAttribute( "midigroup" );
		newTrack->loadTrackSpecificSettings( settings );

		// The baked clip already contains the arpeggiated notes: do not
		// arpeggiate (or chordify) them a second time on the new track.
		newTrack->m_arpeggio.m_arpEnabledModel.setValue( false );
		newTrack->m_noteStacking.m_chordsEnabledModel.setValue( false );
	}
	newTrack->setName( name() + " ARP" );

	auto* clip = dynamic_cast<MidiClip*>( newTrack->createClip( sourceClip->startPosition() ) );
	if( clip == nullptr )
	{
		return nullptr;
	}
	clip->changeLength( sourceClip->length() );

	const auto direction = static_cast<InstrumentFunctionArpeggio::ArpDirection>(
		m_arpeggio.m_arpDirectionModel.value() );
	const auto arpMode = static_cast<InstrumentFunctionArpeggio::ArpMode>(
		m_arpeggio.m_arpModeModel.value() );

	// Slice a per-note curve (detuning/volume/panning) to the step range
	// [relStart, relEnd] relative to the source note's start, rebased to 0.
	// The boundary nodes carry the curve values at the slice edges (and an
	// exact node's in/out values), so the sliced curve moves exactly like
	// the source note's curve during this step instead of jumping to 0.
	// Returns nullptr when the source note has no curve, keeping the baked
	// note's static value.
	auto sliceCurve = []( const auto& srcHelper, int relStart, int relEnd )
	{
		using HelperType = std::remove_reference_t<decltype( *srcHelper )>;
		if( !srcHelper || !srcHelper->hasAutomation() )
		{
			return std::shared_ptr<HelperType>{};
		}

		auto cloned = std::make_shared<HelperType>( *srcHelper );
		auto* curveClip = cloned->automationClip();

		float startIn = curveClip->valueAt( TimePos( relStart ) );
		float startOut = startIn;
		if( const auto startIt = curveClip->getTimeMap().find( TimePos( relStart ) );
			startIt != curveClip->getTimeMap().end() )
		{
			startIn = INVAL( startIt );
			startOut = OUTVAL( startIt );
		}
		const float endVal = curveClip->valueAt( TimePos( relEnd ) );

		struct SliceNode { int pos; float in; float out; };
		std::vector<SliceNode> interior;
		for( auto it = curveClip->getTimeMap().begin(); it != curveClip->getTimeMap().end(); ++it )
		{
			const int p = POS( it );
			if( p > relStart && p < relEnd )
			{
				interior.push_back( { p, INVAL( it ), OUTVAL( it ) } );
			}
		}

		curveClip->clear();
		curveClip->putValues( TimePos( 0 ), startIn, startOut, false, true );
		for( const auto& node : interior )
		{
			curveClip->putValues( TimePos( node.pos - relStart ), node.in, node.out, false, true );
		}
		if( relEnd > relStart )
		{
			curveClip->putValues( TimePos( relEnd - relStart ), endVal, endVal, false, true );
		}

		return cloned;
	};

	// One arpeggio series to bake. In Free/Sync every source note runs its
	// own series; in Sort mode the notes starting together form one series
	// (sorted by key, driven by the first note's length), like live play.
	struct BakeSeries
	{
		std::vector<const Note*> sources;
		int start = 0;
		int end = 0;
		int seqLen = 0;
	};
	std::vector<BakeSeries> seriesList;
	if( arpMode == InstrumentFunctionArpeggio::ArpMode::Sort )
	{
		std::map<int, std::vector<const Note*>> groups;
		for( const Note* n : sourceClip->notes() )
		{
			if( n != nullptr )
			{
				groups[ static_cast<int>( n->pos() ) ].push_back( n );
			}
		}
		for( auto& groupPair : groups )
		{
			auto& group = groupPair.second;
			BakeSeries s;
			s.start = groupPair.first;
			// The live series runs for the triggering (first in clip
			// order) note's length.
			s.end = s.start + std::max( 1, static_cast<int>( group.front()->length() ) );
			std::sort( group.begin(), group.end(), []( const Note* a, const Note* b )
			{
				return a->key() < b->key();
			} );
			s.sources = group;
			s.seqLen = std::max( 1, sequenceLength * static_cast<int>( group.size() ) );
			seriesList.push_back( s );
		}
	}
	else
	{
		for( const Note* n : sourceClip->notes() )
		{
			if( n == nullptr )
			{
				continue;
			}
			BakeSeries s;
			s.sources = { n };
			s.start = static_cast<int>( n->pos() );
			s.end = s.start + std::max( 1, static_cast<int>( n->length() ) );
			s.seqLen = sequenceLength;
			seriesList.push_back( s );
		}
	}

	for( const auto& series : seriesList )
	{
		const int seqLen = series.seqLen;
		const int seqCycleRange = std::max( 1, seqLen / repeats );
		int step = 0;

		for( int stepStart = series.start; stepStart < series.end; stepStart += stepTicks, ++step )
		{
			if( skipRate > 0.f && fastRandInc( 100.f ) <= skipRate )
			{
				continue;
			}

			auto dir = direction;
			if( missRate > 0.f && fastRandInc( 100.f ) <= missRate )
			{
				dir = InstrumentFunctionArpeggio::ArpDirection::Random;
			}

			int index = 0;
			if( dir == InstrumentFunctionArpeggio::ArpDirection::Up
				|| dir == InstrumentFunctionArpeggio::ArpDirection::Down )
			{
				index = step % seqLen;
			}
			else if( dir == InstrumentFunctionArpeggio::ArpDirection::UpAndDown
				|| dir == InstrumentFunctionArpeggio::ArpDirection::DownAndUp )
			{
				int cycleLength = seqLen * 2 - 2 * repeats;
				if( cycleLength <= 0 ) { cycleLength = seqLen; }
				index = step % cycleLength;
				if( index >= seqLen )
				{
					const int downDiv = std::max( 1, seqLen - 1 );
					index = seqLen - ( index % downDiv ) - repeats;
				}
			}
			else
			{
				index = fastRand( seqLen );
			}

			index = std::abs( index ) / repeats;
			if( cycleSteps > 0 && dir != InstrumentFunctionArpeggio::ArpDirection::Random )
			{
				index *= cycleSteps + 1;
				index %= seqCycleRange;
			}
			if( dir == InstrumentFunctionArpeggio::ArpDirection::Down
				|| dir == InstrumentFunctionArpeggio::ArpDirection::DownAndUp )
			{
				index = std::max( 0, seqCycleRange - index - 1 );
			}

			// Resolve the source note this slice is built from and its
			// pitch, mirroring the live arpeggiator.
			const Note* sourceNote = nullptr;
			int subKey = 0;
			if( arpMode == InstrumentFunctionArpeggio::ArpMode::Sort )
			{
				const int numSources = std::max( 1, static_cast<int>( series.sources.size() ) );
				const int totalChordSize = std::max( 1, chordSize * numSources );
				const auto octaveDiv = std::div( index, totalChordSize );
				const auto arpDiv = std::div( std::abs( octaveDiv.rem ), numSources );
				const int srcIdx = std::clamp( arpDiv.rem, 0, numSources - 1 );
				const int chordIdx = std::clamp( arpDiv.quot, 0, chordSize - 1 );
				sourceNote = series.sources[static_cast<size_t>( srcIdx )];
				subKey = sourceNote->key() + chord[chordIdx]
					+ octaveDiv.quot * KeysPerOctave;
			}
			else
			{
				sourceNote = series.sources.front();
				const int chordIndex = std::clamp( std::abs( index ) % chordSize, 0, chordSize - 1 );
				subKey = sourceNote->key()
					+ ( index / chordSize ) * KeysPerOctave
					+ chord[chordIndex];
			}
			if( subKey < 0 || subKey >= NumKeys )
			{
				continue;
			}

			int start = stepStart;
			int length = gateTicks;
			if( humanizeTicks > 0 )
			{
				start += fastRandInc( -humanizeTicks, humanizeTicks );
				length += fastRandInc( -humanizeTicks, humanizeTicks );
			}
			start = std::clamp( start, series.start, series.end - 1 );
			length = std::clamp( length, 1, series.end - start );

			// Slice the source note's curves to this step, so the baked
			// note bends and changes volume/panning exactly like the
			// live slice would.
			const int relStart = start - static_cast<int>( sourceNote->pos() );
			const int relEnd = relStart + length;
			auto detCurve = sliceCurve( sourceNote->detuning(), relStart, relEnd );
			auto volCurve = sliceCurve( sourceNote->volumeAutomation(), relStart, relEnd );
			auto panCurve = sliceCurve( sourceNote->panningAutomation(), relStart, relEnd );

			// The static start values come from the sliced curves when
			// present (first-period gain and note-on velocity).
			float baseVolume = static_cast<float>( sourceNote->getVolume() );
			if( volCurve )
			{
				baseVolume = volCurve->automationClip()->valueAt( TimePos( 0 ) );
			}
			volume_t volume = static_cast<volume_t>( baseVolume );
			if( velocityRandom > 0 )
			{
				const float factor = 1.f + fastRand( -velocityRandom, velocityRandom ) * 0.01f;
				volume = static_cast<volume_t>( std::clamp( baseVolume * factor,
					static_cast<float>( MinVolume ), static_cast<float>( MaxVolume ) ) );
			}

			panning_t bakedPanning = sourceNote->getPanning();
			if( panCurve )
			{
				bakedPanning = static_cast<panning_t>( std::clamp(
					std::lround( panCurve->automationClip()->valueAt( TimePos( 0 ) ) ),
					static_cast<long>( PanningLeft ), static_cast<long>( PanningRight ) ) );
			}

			clip->addNote( Note( TimePos( length ), TimePos( start ), subKey,
				volume, bakedPanning, detCurve, volCurve, panCurve ), false );
		}
	}

	return clip;
}




void InstrumentTrack::saveTrackSpecificSettings(QDomDocument& doc, QDomElement& thisElement, bool presetMode)
{
	m_volumeModel.saveSettings( doc, thisElement, "vol" );
	m_panningModel.saveSettings( doc, thisElement, "pan" );
	m_pitchModel.saveSettings( doc, thisElement, "pitch" );
	m_pitchRangeModel.saveSettings( doc, thisElement, "pitchrange" );
	m_swingModel.saveSettings( doc, thisElement, "trackswing" );
	m_velocitySensitivityModel.saveSettings( doc, thisElement, "velsensitivity" );
	m_velocityRandomModel.saveSettings( doc, thisElement, "velrandom" );
	m_humanizeTimingModel.saveSettings( doc, thisElement, "humtiming" );
	m_humanizeVelocityModel.saveSettings( doc, thisElement, "humvelocity" );
	m_humanizeLengthModel.saveSettings( doc, thisElement, "humlength" );
	m_humanizeReferenceModel.saveSettings( doc, thisElement, "humreference" );

	if( !m_velocityMappings.empty() )
	{
		QDomElement mappings = doc.createElement( "velocitymappings" );
		for( const auto& mapping : m_velocityMappings )
		{
			QDomElement element = doc.createElement( "mapping" );
			element.setAttribute( "id", mapping.targetIsSavedId
				? mapping.targetId : ProjectJournal::idToSave( mapping.targetId ) );
			element.setAttribute( "trigger", static_cast<int>( mapping.triggerType ) );
			element.setAttribute( "midich", mapping.midiChannel );
			element.setAttribute( "midicc", mapping.midiController );
			element.setAttribute( "min", mapping.minValue );
			element.setAttribute( "max", mapping.maxValue );
			element.setAttribute( "invert", mapping.invert ? 1 : 0 );
			element.setAttribute( "enabled", mapping.enabled ? 1 : 0 );
			mappings.appendChild( element );
		}
		thisElement.appendChild( mappings );
	}

	m_mixerChannelModel.saveSettings( doc, thisElement, "mixch" );
	m_midiGroupModel.saveSettings( doc, thisElement, "midigroup" );
	m_maxPolyphonyModel.saveSettings( doc, thisElement, "polyphony" );
	m_baseNoteModel.saveSettings( doc, thisElement, "basenote" );
	m_firstKeyModel.saveSettings(doc, thisElement, "firstkey");
	m_lastKeyModel.saveSettings(doc, thisElement, "lastkey");
	m_useMasterPitchModel.saveSettings( doc, thisElement, "usemasterpitch");
	m_microtuner.saveSettings(doc, thisElement);

	// Save MIDI CC stuff
	m_midiCCEnable->saveSettings(doc, thisElement, "enablecc");
	QDomElement midiCC = doc.createElement("midicontrollers");
	thisElement.appendChild(midiCC);
	for (int i = 0; i < MidiControllerCount; ++i)
	{
		m_midiCCModel[i]->saveSettings(doc, midiCC, "cc" + QString::number(i));
	}

	if( m_instrument != nullptr )
	{
		QDomElement i = doc.createElement( "instrument" );
		i.setAttribute( "name", m_instrument->descriptor()->name );
		QDomElement ins = m_instrument->saveState( doc, i );
		if(m_instrument->key().isValid()) {
			ins.appendChild( m_instrument->key().saveXML( doc ) );
		}
		thisElement.appendChild( i );
	}
	m_soundShaping.saveState( doc, thisElement );
	m_noteStacking.saveState( doc, thisElement );
	m_arpeggio.saveState( doc, thisElement );

	// Save the midi port info if we are not in song saving mode, e.g. in
	// track cloning mode or if we are in song saving mode and the user
	// has chosen not to discard the MIDI connections.
	if (!Engine::getSong()->isSavingProject() ||
	    !Engine::getSong()->getSaveOptions().discardMIDIConnections.value())
	{
		// Don't save auto assigned midi device connection
		bool hasAuto = m_hasAutoMidiDev;
		autoAssignMidiDevice(false);

		// Only save the MIDI port information if we are not saving a preset.
		if (!presetMode)
		{
			m_midiPort.saveState(doc, thisElement);
		}

		autoAssignMidiDevice(hasAuto);
	}

	m_audioBusHandle.effects()->saveState(doc, thisElement);
}




void InstrumentTrack::loadTrackSpecificSettings( const QDomElement & thisElement )
{
	// don't delete instrument in preview mode if it's the same
	// we can't do this for other situations due to some issues with linked models
	bool reuseInstrument = m_previewMode && m_instrument && m_instrument->nodeName() == getSavedInstrumentName(thisElement);
	// remove the InstrumentPlayHandle if and only if we need to delete the instrument
	silenceAllNotes(!reuseInstrument);

	lock();

	m_volumeModel.loadSettings( thisElement, "vol" );
	m_panningModel.loadSettings( thisElement, "pan" );
	m_pitchRangeModel.loadSettings( thisElement, "pitchrange" );
	m_swingModel.loadSettings( thisElement, "trackswing" );
	m_velocitySensitivityModel.loadSettings( thisElement, "velsensitivity" );
	m_velocityRandomModel.loadSettings( thisElement, "velrandom" );
	m_humanizeTimingModel.loadSettings( thisElement, "humtiming" );
	m_humanizeVelocityModel.loadSettings( thisElement, "humvelocity" );
	m_humanizeLengthModel.loadSettings( thisElement, "humlength" );
	m_humanizeReferenceModel.loadSettings( thisElement, "humreference" );

	m_velocityMappings.clear();
	for( QDomElement element = thisElement.firstChildElement( "velocitymappings" ).firstChildElement( "mapping" );
		!element.isNull(); element = element.nextSiblingElement( "mapping" ) )
	{
		VelocityMapping mapping;
		mapping.targetId = element.attribute( "id" ).toUInt();
		mapping.triggerType = static_cast<MappingTriggerType>(
			element.attribute( "trigger", "0" ).toInt() );
		mapping.midiChannel = element.attribute( "midich", "0" ).toInt();
		mapping.midiController = element.attribute( "midicc", "0" ).toInt();
		mapping.minValue = element.attribute( "min" ).toFloat();
		mapping.maxValue = element.attribute( "max" ).toFloat();
		mapping.invert = element.attribute( "invert", "0" ).toInt() != 0;
		mapping.enabled = element.attribute( "enabled", "1" ).toInt() != 0;
		mapping.targetIsSavedId = true;
		m_velocityMappings.push_back( mapping );
	}

	m_pitchModel.loadSettings( thisElement, "pitch" );
	m_mixerChannelModel.setRange( 0, Engine::mixer()->numChannels()-1 );
	if ( !m_previewMode )
	{
		m_mixerChannelModel.loadSettings( thisElement, "mixch" );
		m_midiGroupModel.loadSettings( thisElement, "midigroup" );
		m_maxPolyphonyModel.loadSettings( thisElement, "polyphony" );
	}
	m_baseNoteModel.loadSettings( thisElement, "basenote" );
	m_firstKeyModel.loadSettings(thisElement, "firstkey");
	m_lastKeyModel.loadSettings(thisElement, "lastkey");
	m_useMasterPitchModel.loadSettings( thisElement, "usemasterpitch");
	m_microtuner.loadSettings(thisElement);

	// clear effect-chain just in case we load an old preset without FX-data
	m_audioBusHandle.effects()->clear();

	// We set MIDI CC enable to false so the knobs don't trigger MIDI CC events while
	// they are being loaded. After all knobs are loaded we load the right value of m_midiCCEnable.
	m_midiCCEnable->setValue(false);

	QDomNode node = thisElement.firstChild();
	while( !node.isNull() )
	{
		if( node.isElement() )
		{
			if( m_soundShaping.nodeName() == node.nodeName() )
			{
				m_soundShaping.restoreState( node.toElement() );
			}
			else if( m_noteStacking.nodeName() == node.nodeName() )
			{
				m_noteStacking.restoreState( node.toElement() );
			}
			else if( m_arpeggio.nodeName() == node.nodeName() )
			{
				m_arpeggio.restoreState( node.toElement() );
			}
			else if( m_midiPort.nodeName() == node.nodeName() )
			{
				m_midiPort.restoreState( node.toElement() );
			}
			else if (m_audioBusHandle.effects()->nodeName() == node.nodeName())
			{
				m_audioBusHandle.effects()->restoreState(node.toElement());
			}
			else if(node.nodeName() == "instrument")
			{
				using PluginKey = Plugin::Descriptor::SubPluginFeatures::Key;
				auto keyElem = node.toElement().elementsByTagName("key").item(0).toElement();
				std::unique_ptr<PluginKey> key;
				if (!keyElem.isNull())
				{
					key = std::make_unique<PluginKey>(keyElem);
				}

				if (reuseInstrument)
				{
					if (m_instrument) { m_instrument->restoreState(node.firstChildElement()); }
				}
				else
				{
					delete m_instrument;
					m_instrument = nullptr;
					m_instrument = Instrument::instantiate(
						node.toElement().attribute("name"), this, key.get());
					if (m_instrument)
					{
						m_instrument->restoreState(node.firstChildElement());
					}
					emit instrumentChanged();
				}
			}
			else if (node.nodeName() == "midicontrollers")
			{
				for (int i = 0; i < MidiControllerCount; ++i)
				{
					m_midiCCModel[i]->loadSettings(node.toElement(), "cc" + QString::number(i));
				}
			}
			// velocity mappings are loaded above from the same element;
			// without this branch the compat fallback below would try to
			// instantiate "velocitymappings" as an instrument plugin.
			else if( node.nodeName() == "velocitymappings" )
			{
			}
			// compat code - if node-name doesn't match any known
			// one, we assume that it is an instrument-plugin
			// which we'll try to load
			else if(AutomationClip::classNodeName() != node.nodeName() &&
					ControllerConnection::classNodeName() != node.nodeName() &&
					!node.toElement().hasAttribute( "id" ))
			{
				delete m_instrument;
				m_instrument = nullptr;
				m_instrument = Instrument::instantiate(
					node.nodeName(), this, nullptr, true);
				if (m_instrument->nodeName() == node.nodeName())
				{
					m_instrument->restoreState(node.toElement());
				}
				emit instrumentChanged();
			}
		}
		node = node.nextSibling();
	}

	// Load the right value of m_midiCCEnable
	m_midiCCEnable->loadSettings(thisElement, "enablecc");

	updatePitchRange();
	unlock();
}




void InstrumentTrack::setPreviewMode( const bool value )
{
	m_previewMode = value;
}




void InstrumentTrack::replaceInstrument(DataFile dataFile)
{
	// loadSettings clears the mixer channel, so we save it here and set it back later
	int mixerChannel = mixerChannelModel()->value();

	InstrumentTrack::removeMidiPortNode(dataFile);
	
	//Replacing an instrument shouldn't change the solo/mute state.
	bool oldMute = isMuted();
	bool oldSolo = isSolo();
	bool oldMutedBeforeSolo = isMutedBeforeSolo();

	loadPreset(dataFile.content().toElement());
	
	setMuted(oldMute);
	setSolo(oldSolo);
	setMutedBeforeSolo(oldMutedBeforeSolo);
	
	m_mixerChannelModel.setValue(mixerChannel);
	Engine::getSong()->setModified();
}




QString InstrumentTrack::getSavedInstrumentName(const QDomElement &thisElement) const
{
	QDomElement elem = thisElement.firstChildElement("instrument");
	if (!elem.isNull())
	{
		return elem.attribute("name");
	}
	return "";
}




Instrument * InstrumentTrack::loadInstrument(const QString & _plugin_name,
	const Plugin::Descriptor::SubPluginFeatures::Key *key, bool keyFromDnd)
{
	if(keyFromDnd)
		Q_ASSERT(!key);

	silenceAllNotes( true );

	lock();
	delete m_instrument;
	m_instrument = Instrument::instantiate(_plugin_name, this,
					key, keyFromDnd);
	unlock();
	setName(m_instrument->displayName());

	emit instrumentChanged();

	return m_instrument;
}



InstrumentTrack *InstrumentTrack::s_autoAssignedTrack = nullptr;

void InstrumentTrack::autoAssignMidiDevice(bool assign)
{
	if (assign)
	{
		if (s_autoAssignedTrack)
		{
			s_autoAssignedTrack->autoAssignMidiDevice(false);
		}
		s_autoAssignedTrack = this;
	}

	const QString &device = ConfigManager::inst()->value("midi", "midiautoassign");
	if ( Engine::audioEngine()->midiClient()->isRaw() && device != "none" )
	{
		m_midiPort.setReadable( assign );
		m_hasAutoMidiDev = assign;
		return;
	}

	// Check if the device exists
	if ( Engine::audioEngine()->midiClient()->readablePorts().indexOf(device) >= 0 )
	{
		m_midiPort.subscribeReadablePort(device, assign);
		m_hasAutoMidiDev = assign;
	}
}


void InstrumentTrack::randomizeParameters(bool randomizePitch)
{
	addJournalCheckPoint();

	// The effect-chain parameters randomized below live on the mixer channel,
	// outside this track's journal state - snapshot them separately.
	EffectChain* fxChain = (audioBusHandle() && audioBusHandle()->effects())
		? audioBusHandle()->effects() : nullptr;
	if (fxChain) { fxChain->addJournalCheckPoint(); }

	// Every AutomatableModel::setValue() pushes its own journal checkpoint, so
	// suppress journalling for the whole batch: the track (and fx chain)
	// checkpoints above make this a single undo step instead of hundreds.
	auto* journal = Engine::projectJournal();
	const bool prevJournalling = journal ? journal->isJournalling() : true;
	if (journal) { journal->setJournalling(false); }

	if (randomizePitch)
	{
		m_pitchModel.setValue(static_cast<float>((rand() % 25 - 12) * 100));
	}
	m_panningModel.setValue(static_cast<float>((rand() % 161) - 80));

	QList<AutomatableModel*> models = findChildren<AutomatableModel*>();
	if (m_instrument)
	{
		models.append(m_instrument->findChildren<AutomatableModel*>());
	}

	for (auto* m : models)
	{
		// Invariant: Never mute/solo tracks, never change track group, and never scramble mixer channel routing
		if (!m || m == &m_pitchModel || m == &m_volumeModel || m == &m_panningModel ||
			m == &m_mutedModel || m == &m_soloModel ||
			m == &m_mixerChannelModel || m == &m_midiGroupModel || m == &m_maxPolyphonyModel ||
			m == &m_baseNoteModel || m == &m_firstKeyModel || m == &m_lastKeyModel)
		{
			continue;
		}

		const QString name = (m->displayName().isEmpty() ? m->objectName() : m->displayName()).toLower();
		if (name.contains("mute") || name.contains("solo") ||
			name.contains("mixer") || name.contains("channel") ||
			name.contains("group") || name.contains("routing") || name.contains("route") ||
			name.contains("bypass"))
		{
			continue;
		}
		if (name.contains("master volume") || name.contains("master vol"))
		{
			if (auto fm = m->dynamicCast<FloatModel>())
			{
				fm->setValue(0.7f + 0.3f * (static_cast<float>(rand()) / RAND_MAX));
			}
			continue;
		}

		if (name.contains("enable") || name.contains("active") || name.contains("power"))
		{
			if (auto bm = m->dynamicCast<BoolModel>())
			{
				bm->setValue(true);
			}
			continue;
		}

		if (!randomizePitch && (name.contains("coarse") || name.contains("semi") || name.contains("octave") || name.contains("pitch") || name.contains("detun") || name.contains("fine")))
		{
			continue;
		}

		if (name.contains("cutoff"))
		{
			if (auto fm = m->dynamicCast<FloatModel>())
			{
				float minVal = fm->minValue();
				float maxVal = fm->maxValue();
				if (std::isfinite(minVal) && std::isfinite(maxVal) && maxVal > minVal)
				{
					// Ensure cutoff is between 25% and 100% of range so filter isn't muffled
					float r = 0.25f + 0.75f * (static_cast<float>(rand()) / static_cast<float>(RAND_MAX));
					fm->setValue(minVal + r * (maxVal - minVal));
				}
			}
			continue;
		}

		if (name.contains("resonance") || name.contains("filter q") || name.contains("res") || name == "q")
		{
			if (auto fm = m->dynamicCast<FloatModel>())
			{
				float minVal = fm->minValue();
				float maxVal = fm->maxValue();
				if (std::isfinite(minVal) && std::isfinite(maxVal) && maxVal > minVal)
				{
					// Cap resonance at 70% of range to prevent ear-damaging volume spikes or speaker distortion
					float maxSafe = minVal + 0.70f * (maxVal - minVal);
					float r = static_cast<float>(rand()) / static_cast<float>(RAND_MAX);
					fm->setValue(minVal + r * (maxSafe - minVal));
				}
			}
			continue;
		}

		if (name.contains("attack"))
		{
			if (auto fm = m->dynamicCast<FloatModel>())
			{
				float minVal = fm->minValue();
				float maxVal = fm->maxValue();
				if (std::isfinite(minVal) && std::isfinite(maxVal) && maxVal > minVal)
				{
					// Keep attack brisk (0 to 25% of range)
					float r = 0.25f * (static_cast<float>(rand()) / static_cast<float>(RAND_MAX));
					fm->setValue(minVal + r * (maxVal - minVal));
				}
			}
			continue;
		}

		if (name.contains("release") || name.contains("rel"))
		{
			if (auto fm = m->dynamicCast<FloatModel>())
			{
				float minVal = fm->minValue();
				float maxVal = fm->maxValue();
				if (std::isfinite(minVal) && std::isfinite(maxVal) && maxVal > minVal)
				{
					// Cap release to prevent excessive overlapping voices and runaway CPU load (max 25% or 1.2s)
					float maxRel = std::min(maxVal, minVal + 0.25f * (maxVal - minVal));
					if (maxRel > 1.2f && minVal < 1.2f) { maxRel = 1.2f; }
					float r = static_cast<float>(rand()) / static_cast<float>(RAND_MAX);
					fm->setValue(minVal + r * (maxRel - minVal));
				}
			}
			continue;
		}

		if (name.contains("osc 1 vol") || name.contains("osc 1 volume") || name.contains("osc 1 level") || name.contains("osc1 vol") || name.contains("osc1 level"))
		{
			if (auto fm = m->dynamicCast<FloatModel>())
			{
				float minVal = fm->minValue();
				float maxVal = fm->maxValue();
				if (std::isfinite(minVal) && std::isfinite(maxVal) && maxVal > minVal)
				{
					// Keep osc 1 volume at least 50%
					float r = 0.5f + 0.5f * (static_cast<float>(rand()) / static_cast<float>(RAND_MAX));
					fm->setValue(minVal + r * (maxVal - minVal));
				}
			}
			continue;
		}

		if (auto fm = m->dynamicCast<FloatModel>())
		{
			float minVal = fm->minValue();
			float maxVal = fm->maxValue();
			if (std::isfinite(minVal) && std::isfinite(maxVal) && maxVal > minVal)
			{
				float r = static_cast<float>(rand()) / static_cast<float>(RAND_MAX);
				fm->setValue(minVal + r * (maxVal - minVal));
			}
		}
		else if (auto im = m->dynamicCast<IntModel>())
		{
			int minVal = im->minValue();
			int maxVal = im->maxValue();
			if (maxVal > minVal && (maxVal - minVal) <= 64)
			{
				im->setValue(minVal + (rand() % (maxVal - minVal + 1)));
			}
		}
		else if (auto bm = m->dynamicCast<BoolModel>())
		{
			bm->setValue((rand() % 2) == 1);
		}
	}

	if (audioBusHandle() && audioBusHandle()->effects())
	{
		for (Effect* e : audioBusHandle()->effects()->effects())
		{
			if (!e) { continue; }
			const auto fxModels = e->findChildren<AutomatableModel*>();
			for (auto* fm_obj : fxModels)
			{
				if (auto fm = fm_obj->dynamicCast<FloatModel>())
				{
					float minVal = fm->minValue();
					float maxVal = fm->maxValue();
					if (std::isfinite(minVal) && std::isfinite(maxVal) && maxVal > minVal)
					{
						float r = static_cast<float>(rand()) / static_cast<float>(RAND_MAX);
						fm->setValue(minVal + r * (maxVal - minVal));
					}
				}
			}
		}
	}

	// Invariant: Guarantee instruments are audible, never left muted or soloed
	m_mutedModel.setValue(false);
	setMuted(false);
	m_soloModel.setValue(false);

	if (m_instrument)
	{
		m_instrument->randomize();
	}

	if (Engine::getSong())
	{
		Engine::getSong()->setModified();
	}

	if (journal) { journal->setJournalling(prevJournalling); }
}


} // namespace lmms

/*
 * InstrumentTrack.h - declaration of class InstrumentTrack, a track which
 *                     holds an instrument-plugin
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

#ifndef LMMS_INSTRUMENT_TRACK_H
#define LMMS_INSTRUMENT_TRACK_H


#include <array>
#include <atomic>
#include <vector>

#include "AudioBusHandle.h"
#include "InstrumentFunctions.h"
#include "InstrumentSoundShaping.h"
#include "Microtuner.h"
#include "Midi.h"
#include "MidiEventProcessor.h"
#include "MidiPort.h"
#include "NotePlayHandle.h"
#include "Piano.h"
#include "Plugin.h"
#include "Track.h"


namespace lmms
{


class Instrument;
class DataFile;
class MidiClip;

namespace gui
{

class InstrumentTrackView;
class InstrumentTrackWindow;
class InstrumentTuningView;
class MidiCCRackView;

} // namespace gui


class LMMS_EXPORT InstrumentTrack : public Track, public MidiEventProcessor
{
	Q_OBJECT
	mapPropertyFromModel(int,getVolume,setVolume,m_volumeModel);
public:
	InstrumentTrack( TrackContainer* tc );
	~InstrumentTrack() override;

	// used by instrument
	void processAudioBuffer( SampleFrame* _buf, const f_cnt_t _frames,
							NotePlayHandle * _n );

	//! Smoothed share of the audio period spent processing this track (0..1).
	float cpuLoad() const { return m_cpuLoad.load( std::memory_order_relaxed ); }

	MidiEvent applyMasterKey( const MidiEvent& event );

	void processInEvent( const MidiEvent& event, const TimePos& time = TimePos(), f_cnt_t offset = 0 ) override;
	void processOutEvent( const MidiEvent& event, const TimePos& time = TimePos(), f_cnt_t offset = 0 ) override;
	// silence all running notes played by this track
	void silenceAllNotes( bool removeIPH = false );

	bool isSustainPedalPressed() const
	{
		return m_sustainPedalPressed;
	}

	f_cnt_t beatLen( NotePlayHandle * _n ) const;


	// for capturing note-play-events -> need that for arpeggio,
	// filter and so on
	void playNote( NotePlayHandle * _n, SampleFrame* _working_buffer );

	QString instrumentName() const;
	const Instrument *instrument() const
	{
		return m_instrument;
	}

	Instrument *instrument()
	{
		return m_instrument;
	}

	void deleteNotePluginData( NotePlayHandle * _n );

	// name-stuff
	void setName( const QString & _new_name ) override;

	// translate given key of a note-event to absolute key (i.e.
	// add global master-pitch and base-note of this instrument track)
	int masterKey( int _midi_key ) const;

	// translate pitch to midi-pitch [0,16383]
	int midiPitch() const
	{
		return static_cast<int>( ( ( m_pitchModel.value() + m_pitchModel.range()/2 ) * MidiMaxPitchBend ) / m_pitchModel.range() );
	}

	/*! \brief Returns current range for pitch bend in semitones */
	int midiPitchRange() const
	{
		return m_pitchRangeModel.value();
	}

	// play everything in given frame-range - creates note-play-handles
	bool play( const TimePos & _start, const f_cnt_t _frames,
						const f_cnt_t _frame_base, int _clip_num = -1 ) override;
	// create new view for me
	gui::TrackView* createView( gui::TrackContainerView* tcv ) override;

	// create new track-content-object = clip
	Clip* createClip(const TimePos & pos) override;


	// called by track
	void saveTrackSpecificSettings(QDomDocument& doc, QDomElement& parent, bool presetMode) override;
	void loadTrackSpecificSettings( const QDomElement & _this ) override;

	using Track::setJournalling;


	// load instrument whose name matches given one
	Instrument * loadInstrument(const QString & _instrument_name,
				const Plugin::Descriptor::SubPluginFeatures::Key* key = nullptr,
				bool keyFromDnd = false);

	AudioBusHandle* audioBusHandle()
	{
		return &m_audioBusHandle;
	}

	MidiPort * midiPort()
	{
		return &m_midiPort;
	}

	const IntModel *baseNoteModel() const
	{
		return &m_baseNoteModel;
	}

	IntModel *baseNoteModel()
	{
		return &m_baseNoteModel;
	}

	IntModel *firstKeyModel()
	{
		return &m_firstKeyModel;
	}

	IntModel *lastKeyModel()
	{
		return &m_lastKeyModel;
	}

	bool keyRangeImport() const;

	//! @brief Check if there is a valid mapping for the given key and it is within defined of range.
	bool isKeyMapped(int key) const;

	//! @brief Return first mapped key, based on currently selected keymap or user selection.
	//! @return Number ranging from 0 to NumKeys -1
	int firstKey() const;

	//! @brief Return last mapped key, based on currently selected keymap or user selection.
	//! @return Number ranging from 0 to NumKeys -1
	int lastKey() const;

	//! @brief Return base key number, based on currently selected keymap or user selection.
	//! @return Number ranging from 0 to NumKeys -1
	int baseNote() const;

	//! @brief Return frequency assigned to the base key, based on currently selected keymap.
	//! @return Frequency in Hz
	float baseFreq() const;

	Piano *pianoModel()
	{
		return &m_piano;
	}

	Microtuner *microtuner()
	{
		return &m_microtuner;
	}

	bool isArpeggioEnabled() const
	{
		return m_arpeggio.m_arpEnabledModel.value();
	}

	// simple helper for removing midiport-XML-node when loading presets
	static void removeMidiPortNode( DataFile& dataFile );

	FloatModel * pitchModel()
	{
		return &m_pitchModel;
	}

	FloatModel * volumeModel()
	{
		return &m_volumeModel;
	}

	FloatModel * panningModel()
	{
		return &m_panningModel;
	}

	IntModel* pitchRangeModel()
	{
		return &m_pitchRangeModel;
	}

	// Per-track swing override: -1 = inherit the song swing, 0-100 = percent.
	FloatModel* swingModel()
	{
		return &m_swingModel;
	}

	//! Velocity sensitivity: -100 = fully inverted, 0 = velocity ignored,
	//! 100 = normal. Anything in between blends toward the neutral velocity.
	FloatModel* velocitySensitivityModel()
	{
		return &m_velocitySensitivityModel;
	}

	//! Random velocity variation in percent, applied once per note.
	FloatModel* velocityRandomModel()
	{
		return &m_velocityRandomModel;
	}

	//! Playback-time humanization amounts (timing / velocity / length), in
	//! percent, and the reference the timing jitter is measured against
	//! (0 = grid, 1 = swing, 2 = triplet).
	FloatModel* humanizeTimingModel() { return &m_humanizeTimingModel; }
	FloatModel* humanizeVelocityModel() { return &m_humanizeVelocityModel; }
	FloatModel* humanizeLengthModel() { return &m_humanizeLengthModel; }
	ComboBoxModel* humanizeReferenceModel() { return &m_humanizeReferenceModel; }

	IntModel * mixerChannelModel()
	{
		return &m_mixerChannelModel;
	}

	IntModel * midiGroupModel()
	{
		return &m_midiGroupModel;
	}

	const IntModel * midiGroupModel() const
	{
		return &m_midiGroupModel;
	}

	IntModel * maxPolyphonyModel()
	{
		return &m_maxPolyphonyModel;
	}

	const IntModel * maxPolyphonyModel() const
	{
		return &m_maxPolyphonyModel;
	}

	int maxPolyphony() const
	{
		return m_maxPolyphonyModel.value();
	}

	void enforcePolyphonyLimit( int maxVoices );

	BoolModel* useMasterPitchModel()
	{
		return &m_useMasterPitchModel;
	}

	void setPreviewMode( const bool );

	bool isPreviewMode() const
	{
		return m_previewMode;
	}
	
	void replaceInstrument(DataFile dataFile);

	//! @brief Automatically assign a midi controller to this track, based on the midiautoassign setting
	//! @param assign Set to true to connect the midi device, set to false to disconnect
	void autoAssignMidiDevice(bool assign);

	//! Returns a non-owning pointer to the model for the knob at the given index in the track's MIDI CC rack
	FloatModel* midiCCModel(int index) const { return m_midiCCModel[index].get(); }

	//! Randomizes all automatable parameters (synth knobs, sliders, panning, and effects; pitch optionally)
	void randomizeParameters(bool randomizePitch = false);

	//! Source of a velocity mapping's trigger value.
	enum class MappingTriggerType
	{
		NoteVelocity,       //!< Note velocity, normalized 0-1
		NotePanning,        //!< Note panning, -100..100 normalized to 0-1
		NoteKey,            //!< Note key, 0-127 normalized to 0-1
		NoteLength,         //!< Note length, one bar = 1.0
		NoteDetuning,       //!< Note detuning, -MaxDetuning..MaxDetuning normalized to 0-1
		MidiCC,             //!< MIDI control change (midiChannel/midiController)
		PitchBend,          //!< MIDI pitch bend, 0-16383 normalized to 0-1
		ChannelPressure,    //!< MIDI channel pressure (aftertouch), 0-127 normalized to 0-1
	};

	//! Maps a trigger value (note velocity, pitch bend, a MIDI CC, ...)
	//! onto one automatable control anywhere in the project.
	struct VelocityMapping
	{
		MappingTriggerType triggerType = MappingTriggerType::NoteVelocity;
		//! MIDI channel 1-16, or 0 = any channel. Only for MidiCC/PitchBend/ChannelPressure.
		int midiChannel = 0;
		//! MIDI controller number 0-127. Only for MidiCC.
		int midiController = 0;
		jo_id_t targetId = 0;
		float minValue = 0.0f;
		float maxValue = 1.0f;
		bool invert = false;
		bool enabled = true;
		//! Set while targetId still holds the id as written in the project file.
		bool targetIsSavedId = false;
	};

	std::vector<VelocityMapping>& velocityMappings() { return m_velocityMappings; }
	const std::vector<VelocityMapping>& velocityMappings() const { return m_velocityMappings; }

	//! Applies every enabled mapping matching the given trigger. When
	//! several mappings hit the same control in one call, their offsets
	//! (value - minValue) are summed. \a midiChannel is 1-16 (0 = any) and
	//! \a midiController the CC number, for MidiCC triggers.
	void applyVelocityMappings( float normalizedValue, MappingTriggerType triggerType,
		int midiChannel = 0, int midiController = 0 );

	//! Backward-compatible overload: applies NoteVelocity mappings from a
	//! MIDI velocity (0-127).
	void applyVelocityMappings( int velocity );

	//! Per-note storage key for MIDI-sourced triggers (MidiCC, PitchBend,
	//! ChannelPressure) whose value is kept on the note itself, or -1 for
	//! note-attribute triggers that already live in note fields.
	static int noteTriggerStorageKey( MappingTriggerType triggerType,
		int midiController );
	//! Inverse of noteTriggerStorageKey for keys >= 0.
	static MappingTriggerType triggerTypeFromStorageKey( int key );
	static int triggerControllerFromStorageKey( int key );

	//! Resolves mappings still holding a saved (file) target id to the live
	//! journal objects and marks the target models so their ids are written
	//! back on the next save. Call on the GUI thread after loading a project.
	void resolveVelocityMappingTargets();

	//! Returns the automatable model a mapping points at, or nullptr.
	AutomatableModel* velocityMappingTargetModel( const VelocityMapping& mapping ) const;

	//! Renders the current arpeggio settings over \a sourceClip's notes into a
	//! new MIDI clip on a new instrument track (same instrument). Returns the
	//! new clip, or nullptr when there is nothing to do.
	MidiClip* bakeArpeggio( const MidiClip* sourceClip );

signals:
	void instrumentChanged();
	void midiNoteOn( const lmms::Note& );
	void midiNoteOff( const lmms::Note& );
	void newNote();
	void endNote();

protected:
	QString nodeName() const override
	{
		return "instrumenttrack";
	}

	// get the name of the instrument in the saved data
	QString getSavedInstrumentName(const QDomElement & thisElement) const;


protected slots:
	void updateBaseNote();
	void updatePitch();
	void updatePitchRange();
	void updateMixerChannel();
	void updatePolyphony();


private:
	void processCCEvent(int controller);

	MidiPort m_midiPort;

	NotePlayHandle* m_notes[NumKeys];
	NotePlayHandleList m_sustainedNotes;

	//! How many note-ons are active per key. Atomic: written from the audio
	//! thread and reset from the GUI when all notes are silenced.
	std::array<std::atomic<int>, NumKeys> m_runningMidiNotes;

	bool m_sustainPedalPressed;

	bool m_silentBuffersProcessed;

	bool m_previewMode;

	IntModel m_baseNoteModel;	//!< The "A4" or "440 Hz" key (default 69)
	IntModel m_firstKeyModel;	//!< First key the instrument reacts to
	IntModel m_lastKeyModel;	//!< Last key the instrument reacts to

	bool m_hasAutoMidiDev;
	static InstrumentTrack *s_autoAssignedTrack;

	NotePlayHandleList m_processHandles;

	//! Written by the audio thread, read by the track view's load meter.
	std::atomic<float> m_cpuLoad{0.0f};

	FloatModel m_volumeModel;
	FloatModel m_panningModel;

	AudioBusHandle m_audioBusHandle;

	FloatModel m_pitchModel;
	IntModel m_pitchRangeModel;
	FloatModel m_swingModel;
	FloatModel m_velocitySensitivityModel;
	FloatModel m_velocityRandomModel;
	FloatModel m_humanizeTimingModel;
	FloatModel m_humanizeVelocityModel;
	FloatModel m_humanizeLengthModel;
	ComboBoxModel m_humanizeReferenceModel;
	std::vector<VelocityMapping> m_velocityMappings;
	IntModel m_mixerChannelModel;
	IntModel m_midiGroupModel;
	IntModel m_maxPolyphonyModel;
	BoolModel m_useMasterPitchModel;

	Instrument * m_instrument;
	InstrumentSoundShaping m_soundShaping;
	InstrumentFunctionArpeggio m_arpeggio;
	InstrumentFunctionNoteStacking m_noteStacking;

	Piano m_piano;

	Microtuner m_microtuner;

	std::unique_ptr<BoolModel> m_midiCCEnable;
	std::unique_ptr<FloatModel> m_midiCCModel[MidiControllerCount];

	friend class gui::InstrumentTrackView;
	friend class gui::InstrumentTrackWindow;
	friend class NotePlayHandle;
	friend class gui::InstrumentTuningView;
	friend class gui::MidiCCRackView;

} ;



} // namespace lmms

#endif // LMMS_INSTRUMENT_TRACK_H

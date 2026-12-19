/*
 * MidiClip.cpp - implementation of class MidiClip, which holds notes
 *
 * Copyright (c) 2004-2014 Tobias Doerffel <tobydox/at/users.sourceforge.net>
 * Copyright (c) 2005-2007 Danny McRae <khjklujn/at/yahoo.com>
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

#include "MidiClip.h"

#include <algorithm>
#include <QDomElement>

#include "GuiApplication.h"
#include "InstrumentTrack.h"
#include "MidiClipView.h"
#include "PatternStore.h"
#include "PianoRoll.h"



namespace lmms
{

MidiClip::MidiClip( InstrumentTrack * _instrument_track ) :
	Clip( _instrument_track ),
	m_instrumentTrack( _instrument_track ),
	m_clipType( Type::BeatClip ),
	m_steps( TimePos::stepsPerBar() )
{
	if (_instrument_track->trackContainer()	== Engine::patternStore())
	{
		resizeToFirstTrack();
	}
	init();
}




MidiClip::MidiClip( const MidiClip& other ) :
	Clip(other),
	m_instrumentTrack( other.m_instrumentTrack ),
	m_clipType( other.m_clipType ),
	m_steps( other.m_steps ),
	m_fractionalSteps( other.m_fractionalSteps ),
	m_userSteps( other.m_userSteps )
{
	for (const auto& note : other.m_notes)
	{
		m_notes.push_back(note->clone());
	}

	init();
}


MidiClip::~MidiClip()
{
	emit destroyedMidiClip( this );

	for (const auto& note : m_notes)
	{
		delete note;
	}

	m_notes.clear();
}




void MidiClip::resizeToFirstTrack()
{
	// Resize this track to be the same as existing tracks in the pattern
	if (!m_instrumentTrack || !m_instrumentTrack->trackContainer()) { return; }
	const TrackContainer::TrackList & tracks =
		m_instrumentTrack->trackContainer()->tracks();
	for (const auto& track : tracks)
	{
		if (track->type() == Track::Type::Instrument && track != m_instrumentTrack)
		{
			const auto& instrumentTrackClips = m_instrumentTrack->getClips();
			const auto currentClipIt = std::find(instrumentTrackClips.begin(), instrumentTrackClips.end(), this);
			int currentClip = currentClipIt != instrumentTrackClips.end() ?
				static_cast<int>(std::distance(instrumentTrackClips.begin(), currentClipIt)) : 0;
			if (currentClip >= 0 && currentClip < track->numOfClips())
			{
				auto otherClip = dynamic_cast<MidiClip*>(track->getClip(currentClip));
				if (otherClip)
				{
					m_steps = otherClip->m_steps;
				}
			}
			break;
		}
	}
}




void MidiClip::init()
{
	connect(Engine::getSong(), &Song::timeSignatureChanged, this, &MidiClip::changeTimeSignature);
	if (getTrack()->trackContainer() != Engine::patternStore())
	{
		saveJournallingState(false);
		updateLength();
		restoreJournallingState();
	}
}




void MidiClip::updateLength()
{
	// If the clip hasn't already been manually resized, automatically resize it.
	if (getAutoResize())
	{
		const float ticksPerStep = static_cast<float>(TimePos::ticksPerBar()) / TimePos::stepsPerBar();

		// Find maximum note tick across all notes in clip
		tick_t max_note_tick = 0;
		for (const auto& note : m_notes)
		{
			tick_t note_end = 0;
			if (note->type() == Note::Type::Step || note->length() <= 0)
			{
				note_end = note->pos() + static_cast<tick_t>(ticksPerStep);
			}
			else
			{
				note_end = note->endPos();
			}
			max_note_tick = std::max<tick_t>(max_note_tick, note_end);
		}

		float neededSteps = (max_note_tick > 0 && ticksPerStep > 0.0f)
			? (static_cast<float>(max_note_tick) / ticksPerStep)
			: 0.0f;

		// Auto mode follows the notes exactly (no bar/grid rounding); a
		// manually entered step count stays a lower bound.
		float baseSteps = m_userSteps;
		if (baseSteps <= 0.0f && max_note_tick <= 0)
		{
			baseSteps = static_cast<float>(TimePos::stepsPerBar());
		}
		float effectiveSteps = std::max(baseSteps, neededSteps);
		if (effectiveSteps <= 0.0f)
		{
			effectiveSteps = static_cast<float>(TimePos::stepsPerBar());
		}
		m_fractionalSteps = effectiveSteps;
		m_steps = std::max(1, static_cast<int>(std::ceil(effectiveSteps)));

		if (m_instrumentTrack->trackContainer()->type() == TrackContainer::Type::Pattern)
		{
			changeLength(beatClipLength());
			updatePatternTrack();
			return;
		}

		tick_t max_length = TimePos::ticksPerBar();
		if (max_note_tick > 0)
		{
			max_length = std::max<tick_t>(max_length, max_note_tick);
		}

		// The clip container may stay bar-aligned for the arrangement, but the
		// step count is not rounded to it: it comes from the exact note end.
		changeLength( TimePos( max_length ).nextFullBar() *
							TimePos::ticksPerBar() );
		setStartTimeOffset(TimePos(0));
		updatePatternTrack();
	}
}




TimePos MidiClip::beatClipLength() const
{
	tick_t max_length = 0;
	const tick_t ticksPerStep = TimePos::ticksPerBar() / TimePos::stepsPerBar();

	for (const auto& note : m_notes)
	{
		tick_t note_end = 0;
		if (note->type() == Note::Type::Step || note->length() <= 0)
		{
			note_end = note->pos() + ticksPerStep;
		}
		else
		{
			note_end = note->endPos();
		}
		max_length = std::max<tick_t>(max_length, note_end);
	}

	tick_t stepTicks = 0;
	if (m_fractionalSteps > 0.0f)
	{
		stepTicks = static_cast<tick_t>(std::llround(
			static_cast<double>(m_fractionalSteps) * TimePos::ticksPerBar() / TimePos::stepsPerBar()));
	}
	else if (m_steps > 0)
	{
		stepTicks = static_cast<tick_t>(m_steps * TimePos::ticksPerBar() / TimePos::stepsPerBar());
	}

	max_length = std::max(max_length, stepTicks);

	return TimePos{max_length > 0 ? max_length : TimePos::ticksPerBar()};
}




Note * MidiClip::addNote( const Note & _new_note, const bool _quant_pos )
{
	auto new_note = _new_note.clone();
	if (_quant_pos && gui::getGUI()->pianoRoll())
	{
		new_note->quantizePos(gui::getGUI()->pianoRoll()->quantization());
	}

	instrumentTrack()->lock();
	m_notes.insert(std::upper_bound(m_notes.begin(), m_notes.end(), new_note, Note::lessThan), new_note);
	instrumentTrack()->unlock();

	checkType();
	updateLength();

	emit dataChanged();

	return new_note;
}




NoteVector::const_iterator MidiClip::removeNote(NoteVector::const_iterator it)
{
	instrumentTrack()->lock();
	delete *it;
	auto new_it = m_notes.erase(it);
	instrumentTrack()->unlock();

	checkType();
	updateLength();

	emit dataChanged();
	return new_it;
}

NoteVector::const_iterator MidiClip::removeNote(Note* note)
{
	instrumentTrack()->lock();

	auto it = std::find(m_notes.begin(), m_notes.end(), note);
	if (it != m_notes.end())
	{
		delete *it;
		it = m_notes.erase(it);
	}

	instrumentTrack()->unlock();

	checkType();
	updateLength();

	emit dataChanged();
	return it;
}


// Returns a pointer to the note at specified step, or nullptr if note doesn't exist
Note * MidiClip::noteAtStep(int step)
{
	for (const auto& note : m_notes)
	{
		if (note->pos() == TimePos::stepPosition(step)
			&& note->type() == Note::Type::Step)
		{
			return note;
		}
	}
	return nullptr;
}



void MidiClip::rearrangeAllNotes()
{
	// sort notes by start time
	std::sort(m_notes.begin(), m_notes.end(), Note::lessThan);
	updateLength();
}



void MidiClip::clearNotes()
{
	instrumentTrack()->lock();
	for (const auto& note : m_notes)
	{
		delete note;
	}
	m_notes.clear();
	instrumentTrack()->unlock();

	checkType();
	updateLength();
	emit dataChanged();
}




Note * MidiClip::addStepNote( int step )
{
	Note stepNote = Note(TimePos(DefaultTicksPerBar / 16), TimePos::stepPosition(step));
	stepNote.setType(Note::Type::Step);

	return addNote(stepNote, false);
}




void MidiClip::setStep( int step, bool enabled )
{
	if( enabled )
	{
		if ( !noteAtStep( step ) )
		{
			addStepNote( step );
		}
		return;
	}

	while( Note * note = noteAtStep( step ) )
	{
		removeNote( note );
	}
}



void MidiClip::reverseNotes(const NoteVector& notes)
{
	if (notes.empty()) { return; }

	addJournalCheckPoint();

	// Find the very first start position and the very last end position of all the notes.
	TimePos firstPos = (*std::min_element(notes.begin(), notes.end(), [](const Note* n1, const Note* n2){ return Note::lessThan(n1, n2); }))->pos();
	TimePos lastPos = (*std::max_element(notes.begin(), notes.end(), [](const Note* n1, const Note* n2){ return n1->endPos() < n2->endPos(); }))->endPos();

	for (auto note : notes)
	{
		TimePos newStart = lastPos - (note->pos() - firstPos) - note->length();
		note->setPos(newStart);
	}

	rearrangeAllNotes();
	emit dataChanged();
}



void MidiClip::duplicateNotes(const NoteVector& notes)
{
	if (notes.empty()) { return; }

	addJournalCheckPoint();

	// Offset copies by the total span of the selection so they tile
	// seamlessly right after the originals.
	TimePos firstPos = (*std::min_element(notes.begin(), notes.end(), [](const Note* n1, const Note* n2){ return Note::lessThan(n1, n2); }))->pos();
	TimePos lastEnd = (*std::max_element(notes.begin(), notes.end(), [](const Note* n1, const Note* n2){ return n1->endPos() < n2->endPos(); }))->endPos();
	const tick_t offset = lastEnd.getTicks() - firstPos.getTicks();
	if (offset <= 0) { return; }

	for (const auto& note : notes)
	{
		Note dup(*note);
		dup.setPos(dup.pos() + offset);
		addNote(dup, false);
	}

	rearrangeAllNotes();
	emit dataChanged();
}



void MidiClip::scaleNoteLengths(const NoteVector& notes, float factor)
{
	if (notes.empty() || factor <= 0.0f) { return; }

	addJournalCheckPoint();

	for (auto note : notes)
	{
		if (note->type() == Note::Type::Step) { continue; }
		note->setLength(std::max(1, static_cast<int>(std::round(note->length() * factor))));
	}

	rearrangeAllNotes();
	emit dataChanged();
}



void MidiClip::splitNotes(const NoteVector& notes, TimePos pos)
{
	if (notes.empty()) { return; }

	addJournalCheckPoint();

	for (const auto& note : notes)
	{
		int leftLength = pos.getTicks() - note->pos();
		int rightLength = note->length() - leftLength;

		// Split out of bounds
		if (leftLength <= 0 || rightLength <= 0)
		{
			continue;
		}

		// Reduce note length
		note->setLength(leftLength);

		// Add new note with the remaining length
		Note newNote = Note(*note);
		newNote.setLength(rightLength);
		newNote.setPos(note->pos() + leftLength);

		addNote(newNote, false);
	}
}

void MidiClip::splitNotesAlongLine(const NoteVector notes, TimePos pos1, int key1, TimePos pos2, int key2, bool deleteShortEnds)
{
	if (notes.empty()) { return; }

	// Don't split if the line is horitzontal
	if (key1 == key2) { return; }

	addJournalCheckPoint();

	const auto slope = 1.f * (pos2 - pos1) / (key2 - key1);
	const auto& [minKey, maxKey] = std::minmax(key1, key2);

	for (const auto& note : notes)
	{
		// Skip if the key is <= to minKey, since the line is drawn from the top of minKey to the top of maxKey, but only passes through maxKey - minKey - 1 total keys.
		if (note->key() <= minKey || note->key() > maxKey) { continue; }

		// Subtracting 0.5 to get the line's intercept at the "center" of the key, not the top.
		const TimePos keyIntercept = slope * (note->key() - 0.5 - key1) + pos1;
		if (note->pos() < keyIntercept && note->endPos() > keyIntercept)
		{
			auto newNote1 = Note{*note};
			newNote1.setLength(keyIntercept - note->pos());

			auto newNote2 = Note{*note};
			newNote2.setPos(keyIntercept);
			newNote2.setLength(note->endPos() - keyIntercept);

			if (deleteShortEnds)
			{
				addNote(newNote1.length() >= newNote2.length() ? newNote1 : newNote2, false);
			}
			else
			{
				addNote(newNote1, false);
				addNote(newNote2, false);
			}

			removeNote(note);
		}
	}
}



void MidiClip::setType( Type _new_clip_type )
{
	if( _new_clip_type == Type::BeatClip ||
				_new_clip_type == Type::MelodyClip )
	{
		m_clipType = _new_clip_type;
	}
}




void MidiClip::checkType()
{
	// If all notes are StepNotes, we have a BeatClip
	const auto beatClip = std::all_of(m_notes.begin(), m_notes.end(), [](auto note) { return note->type() == Note::Type::Step; });

	setType(beatClip ? Type::BeatClip : Type::MelodyClip);
}


void MidiClip::exportToXML(QDomDocument& doc, QDomElement& midiClipElement, bool onlySelectedNotes)
{
	midiClipElement.setAttribute("type", static_cast<int>(m_clipType));
	midiClipElement.setAttribute("name", name());
	midiClipElement.setAttribute("autoresize", QString::number(getAutoResize()));
	midiClipElement.setAttribute("off", startTimeOffset());
	
	if (const auto& c = color())
	{
		midiClipElement.setAttribute("color", c->name());
	}
	// as the target of copied/dragged MIDI clip is always an existing
	// MIDI clip, we must not store actual position, instead we store -1
	// which tells loadSettings() not to mess around with position
	if (midiClipElement.parentNode().nodeName() == "clipboard" ||
			midiClipElement.parentNode().nodeName() == "dnddata")
	{
		midiClipElement.setAttribute("pos", -1);
	}
	else
	{
		midiClipElement.setAttribute("pos", startPosition());
	}
	midiClipElement.setAttribute("muted", isMuted());
	midiClipElement.setAttribute("steps", m_steps);
	if (m_fractionalSteps > 0.0f)
	{
		midiClipElement.setAttribute("fractionalSteps", QString::number(m_fractionalSteps, 'f', 6));
	}
	if (m_userSteps > 0.0f)
	{
		midiClipElement.setAttribute("userSteps", QString::number(m_userSteps, 'f', 6));
	}
	midiClipElement.setAttribute("len", length());
	if (!m_generatorData.isEmpty())
	{
		midiClipElement.setAttribute("generator", m_generatorData);
	}

	// now save settings of all notes
	for (auto& note : m_notes)
	{
		if (!onlySelectedNotes || note->selected())
		{
			note->saveState(doc, midiClipElement);
		}
	}
}


void MidiClip::saveSettings( QDomDocument & _doc, QDomElement & _this )
{
	exportToXML(_doc, _this);
}




void MidiClip::loadSettings( const QDomElement & _this )
{
	m_clipType = static_cast<Type>( _this.attribute( "type"
								).toInt() );
	setName( _this.attribute( "name" ) );

	if (_this.hasAttribute("color"))
	{
		setColor(QColor{_this.attribute("color")});
	}

	if( _this.attribute( "pos" ).toInt() >= 0 )
	{
		movePosition( _this.attribute( "pos" ).toInt() );
	}
	if (static_cast<bool>(_this.attribute("muted").toInt()) != isMuted())
	{
		toggleMute();
	}

	clearNotes();

	QDomNode node = _this.firstChild();
	while( !node.isNull() )
	{
		if( node.isElement() &&
			!node.toElement().attribute( "metadata" ).toInt() )
		{
			auto n = new Note;
			n->restoreState( node.toElement() );
			m_notes.push_back( n );
		}
		node = node.nextSibling();
        }

	m_steps = _this.attribute( "steps" ).toInt();
	if( m_steps == 0 )
	{
		m_steps = TimePos::stepsPerBar();
	}
	if (_this.hasAttribute("fractionalSteps"))
	{
		m_fractionalSteps = _this.attribute("fractionalSteps").toFloat();
	}
	else
	{
		m_fractionalSteps = static_cast<float>(m_steps);
	}

	if (_this.hasAttribute("userSteps"))
	{
		m_userSteps = _this.attribute("userSteps").toFloat();
	}
	// Older projects without userSteps are treated as automatic again, so the
	// step count can follow the notes after loading.

	checkType();

	m_generatorData = _this.attribute("generator");

	int len = _this.attribute("len").toInt();     
	if (len <= 0)
	{
		// TODO: Handle with an upgrade method
		updateLength();
	}
	else
	{
		changeLength(len);
	}
	
	setAutoResize(_this.attribute("autoresize", "1").toInt());
	setStartTimeOffset(_this.attribute("off").toInt());

	emit dataChanged();
}




MidiClip *  MidiClip::previousMidiClip() const
{
	return adjacentMidiClipByOffset(-1);
}




MidiClip *  MidiClip::nextMidiClip() const
{
	return adjacentMidiClipByOffset(1);
}




MidiClip * MidiClip::adjacentMidiClipByOffset(int offset) const
{
	auto& clips = m_instrumentTrack->getClips();
	int clipNum = m_instrumentTrack->getClipNum(this) + offset;
	if (clipNum < 0 || static_cast<size_t>(clipNum) >= clips.size()) { return nullptr; }
	return dynamic_cast<MidiClip*>(clips[clipNum]);
}




void MidiClip::clear()
{
	addJournalCheckPoint();
	clearNotes();
}




void MidiClip::addSteps()
{
	m_steps += TimePos::stepsPerBar();
	m_userSteps = static_cast<float>(m_steps);
	updateLength();
	emit dataChanged();
}

void MidiClip::cloneSteps()
{
	int oldLength = m_steps;
	m_steps *= 2; // cloning doubles the track
	m_userSteps = static_cast<float>(m_steps);
	for(int i = 0; i < oldLength; ++i )
	{
		Note *toCopy = noteAtStep( i );
		if( toCopy )
		{
			setStep( oldLength + i, true );
			Note *newNote = noteAtStep( oldLength + i );
			newNote->setKey( toCopy->key() );
			newNote->setLength( toCopy->length() );
			newNote->setPanning( toCopy->getPanning() );
			newNote->setVolume( toCopy->getVolume() );
		}
	}
	updateLength();
	emit dataChanged();
}




void MidiClip::removeSteps()
{
	int n = TimePos::stepsPerBar();
	if( n < m_steps )
	{
		for( int i = m_steps - n; i < m_steps; ++i )
		{
			setStep( i, false );
		}
		m_steps -= n;
		m_userSteps = static_cast<float>(m_steps);
		updateLength();
		emit dataChanged();
	}
}

void MidiClip::setSteps( int newSteps )
{
	if( newSteps < 1 || newSteps == m_steps ) { return; }
	m_userSteps = static_cast<float>(newSteps);
	m_fractionalSteps = static_cast<float>(newSteps);
	if( newSteps < m_steps )
	{
		for( int i = newSteps; i < m_steps; ++i )
		{
			setStep( i, false );
		}
	}
	m_steps = newSteps;
	updateLength();
	if (!getAutoResize() && m_instrumentTrack != nullptr
		&& m_instrumentTrack->trackContainer() != nullptr)
	{
		// Explicit step count also resizes a manually resized clip.
		changeLength(beatClipLength());
	}
	emit dataChanged();
}

void MidiClip::setFractionalSteps( float steps )
{
	if( steps <= 0.0f ) { return; }
	m_userSteps = steps;
	m_fractionalSteps = steps;
	int intSteps = std::max(1, static_cast<int>(std::ceil(steps)));
	if( intSteps < m_steps )
	{
		for( int i = intSteps; i < m_steps; ++i )
		{
			setStep( i, false );
		}
	}
	m_steps = intSteps;
	updateLength();
	if (!getAutoResize() && m_instrumentTrack != nullptr
		&& m_instrumentTrack->trackContainer() != nullptr)
	{
		// Explicit step count also resizes a manually resized clip.
		changeLength(beatClipLength());
	}
	emit dataChanged();
}


void MidiClip::duplicateContent()
{
	addJournalCheckPoint();
	Engine::audioEngine()->requestChangeInModel();
	const tick_t currentLen = length().getTicks();
	if (currentLen <= 0)
	{
		Engine::audioEngine()->doneChangeInModel();
		return;
	}

	NoteVector dups;
	dups.reserve(m_notes.size());
	for (const auto& note : m_notes)
	{
		auto dup = note->clone();
		dup->setPos(dup->pos() + currentLen);
		dups.push_back(dup);
	}
	for (auto* n : dups)
	{
		m_notes.push_back(n);
	}

	if (m_userSteps > 0.0f)
	{
		m_userSteps *= 2.0f;
	}
	if (m_fractionalSteps > 0.0f)
	{
		m_fractionalSteps *= 2.0f;
	}
	if (m_steps > 0)
	{
		m_steps *= 2;
	}
	changeLength(TimePos(currentLen * 2));
	updatePatternTrack();
	Engine::audioEngine()->doneChangeInModel();
	emit dataChanged();
}


void MidiClip::scaleContent(float percentage)
{
	if (percentage <= 0.0f) { return; }
	addJournalCheckPoint();
	const float ratio = percentage / 100.0f;
	Engine::audioEngine()->requestChangeInModel();

	for (auto& note : m_notes)
	{
		note->setPos(static_cast<tick_t>(std::round(note->pos() * ratio)));
		if (note->type() != Note::Type::Step)
		{
			note->setLength(std::max(1, static_cast<int>(std::round(note->length() * ratio))));
		}
	}

	if (m_userSteps > 0.0f)
	{
		m_userSteps = std::max(0.25f, m_userSteps * ratio);
	}
	if (m_fractionalSteps > 0.0f)
	{
		m_fractionalSteps = std::max(0.25f, m_fractionalSteps * ratio);
	}
	if (m_steps > 0)
	{
		m_steps = std::max(1, static_cast<int>(std::round(m_steps * ratio)));
	}
	changeLength(TimePos(std::max(1, static_cast<int>(std::round(length().getTicks() * ratio)))));
	updatePatternTrack();
	Engine::audioEngine()->doneChangeInModel();
	emit dataChanged();
}




gui::ClipView * MidiClip::createView( gui::TrackView * _tv )
{
	return new gui::MidiClipView( this, _tv );
}




void MidiClip::updatePatternTrack()
{
	if (getTrack()->trackContainer() == Engine::patternStore())
	{
		Engine::patternStore()->updatePatternTrack(this);
	}

	if (gui::getGUI() != nullptr
		&& gui::getGUI()->pianoRoll()
		&& gui::getGUI()->pianoRoll()->currentMidiClip() == this)
	{
		gui::getGUI()->pianoRoll()->update();
	}
}




bool MidiClip::empty()
{
	for (const auto& note : m_notes)
	{
		if (note->length() != 0)
		{
			return false;
		}
	}
	return true;
}




void MidiClip::changeTimeSignature()
{
	TimePos last_pos = TimePos::ticksPerBar() - 1;
	for (const auto& note : m_notes)
	{
		if (note->length() < 0 && note->pos() > last_pos)
		{
			last_pos = note->pos() + TimePos::ticksPerBar() / TimePos::stepsPerBar();
		}
	}
	last_pos = last_pos.nextFullBar() * TimePos::ticksPerBar();
	m_steps = std::max<tick_t>(TimePos::stepsPerBar(),
				last_pos.getBar() * TimePos::stepsPerBar());
	updateLength();
}


} // namespace lmms

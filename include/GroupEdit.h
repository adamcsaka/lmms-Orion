/*
 * GroupEdit.h - helpers for editing a collapsed track group as one unit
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

#ifndef LMMS_GROUP_EDIT_H
#define LMMS_GROUP_EDIT_H

#include <vector>

#include "LmmsTypes.h"
#include "Note.h"
#include "TimePos.h"


namespace lmms
{

class AutomationClip;
class Clip;
class MidiClip;
class Track;

namespace gui
{
class TrackContainerView;
}

namespace GroupEdit
{

//! @brief Absolute tick of a clip-local tick.
//!
//! This is the coordinate shared by every clip of a track group:
//! clip start plus the clip's content offset plus the local position.
tick_t absoluteTick( const Clip* clip, tick_t localTick );

//! @brief A half-open range of absolute ticks.
struct Range
{
	tick_t start = 0;
	tick_t end = 0;
	bool valid = false;
};

//! @brief Time range covered by \a notes in absolute ticks.
//!
//! With \a useOldPositions the drag-start values (Note::oldPos/oldLength)
//! are used instead of the current ones.
Range rangeOfNotes( const MidiClip* clip, const NoteVector& notes,
					bool useOldPositions = false );

//! @brief Mirrors note/automation edits of a collapsed group header to all
//! members of its track group.
//!
//! Build one after the user gesture has been fully applied to the source
//! track: the source notes keep their old positions/lengths during a drag,
//! so the gesture range and the applied delta can still be recovered.
//! Operations work on absolute ticks, so they cover the whole timeline and
//! every clip of every member track. They are no-ops when the group is not
//! collapsed, when the source track is not the visible header, or when the
//! group has no editable members.
class Mirror
{
public:
	//! @param sourceClip Clip being edited in the header track. When it lives
	//! in a pattern (Pattern Editor), only the peer clips of the same pattern
	//! are mirrored; in the Song Editor every clip of the members is.
	Mirror( const Track* sourceTrack, gui::TrackContainerView* tcv,
			const Clip* sourceClip = nullptr );
	~Mirror() = default;

	bool isActive() const
	{
		return m_active;
	}

	void setRange( const Range& range )
	{
		m_range = range;
	}

	const Range& range() const
	{
		return m_range;
	}

	//! @brief Adds a single container-level undo checkpoint covering every
	//! member of the group (instead of one checkpoint per clip).
	void addCheckPoint() const;

	//! @brief Moves peer notes/nodes whose absolute start is in range.
	void moveBy( tick_t delta ) const;

	//! @brief Applies \a lengthDelta to peer notes whose absolute start is
	//! in range.
	void resizeBy( tick_t lengthDelta ) const;

	//! @brief Shifts peer notes/nodes starting at/after \a absoluteFrontier.
	void shiftAfter( tick_t absoluteFrontier, tick_t delta ) const;

	//! @brief Mirrors a knife cut given as a line in absolute ticks/keys.
	//!
	//! Automation is split at \a absPos1 with an interpolated node; its later
	//! part is shifted by \a laterDelta (without the modulo wrap of
	//! AutomationClip::shiftNodes).
	void knife( tick_t absPos1, int key1, tick_t absPos2, int key2,
				bool deleteShortEnds, tick_t laterDelta = 0 ) const;

	//! @brief Duplicates peer notes/nodes in range by \a offset.
	void duplicate( tick_t offset ) const;

private:
	bool m_active = false;
	Range m_range;
	gui::TrackContainerView* m_tcv = nullptr;
	std::vector<MidiClip*> m_midiClips;
	std::vector<AutomationClip*> m_automationClips;
};

} // namespace GroupEdit

} // namespace lmms

#endif // LMMS_GROUP_EDIT_H

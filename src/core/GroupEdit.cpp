/*
 * GroupEdit.cpp - helpers for editing a collapsed track group as one unit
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

#include "GroupEdit.h"

#include <algorithm>
#include <limits>

#include "AutomationClip.h"
#include "Clip.h"
#include "MidiClip.h"
#include "Track.h"
#include "TrackContainer.h"
#include "TrackContainerView.h"
#include "TrackView.h"


namespace lmms
{

namespace GroupEdit
{

namespace
{

bool inRange( const Range& range, tick_t absolute )
{
	return range.valid && absolute >= range.start && absolute < range.end;
}

tick_t clipOrigin( const Clip* clip )
{
	return absoluteTick( clip, 0 );
}

} // namespace


tick_t absoluteTick( const Clip* clip, tick_t localTick )
{
	if( clip == nullptr )
	{
		return localTick;
	}
	return clip->startPosition().getTicks()
		+ clip->startTimeOffset().getTicks()
		+ localTick;
}


Range rangeOfNotes( const MidiClip* clip, const NoteVector& notes,
					bool useOldPositions )
{
	Range range;
	if( clip == nullptr || notes.empty() )
	{
		return range;
	}

	tick_t lowest = std::numeric_limits<tick_t>::max();
	tick_t highest = std::numeric_limits<tick_t>::lowest();
	for( const Note* note : notes )
	{
		if( note == nullptr )
		{
			continue;
		}
		const tick_t start = useOldPositions
			? note->oldPos().getTicks() : note->pos().getTicks();
		const tick_t length = useOldPositions
			? note->oldLength().getTicks() : note->length().getTicks();
		lowest = std::min( lowest, start );
		highest = std::max( highest, start + std::max<tick_t>( 0, length ) );
	}

	if( highest < lowest )
	{
		return range;
	}

	range.start = absoluteTick( clip, lowest );
	// Keep zero-length selections usable: the start tick is still inside.
	range.end = absoluteTick( clip, std::max( highest, lowest + 1 ) );
	range.valid = true;
	return range;
}


Mirror::Mirror( const Track* sourceTrack, gui::TrackContainerView* tcv,
				const Clip* sourceClip ) :
	m_tcv( tcv )
{
	if( sourceTrack == nullptr || tcv == nullptr || sourceTrack->groupId() <= 0 )
	{
		return;
	}

	const int groupId = sourceTrack->groupId();
	if( !tcv->isGroupCollapsed( groupId ) )
	{
		return;
	}

	gui::TrackView* sourceView = nullptr;
	for( gui::TrackView* trackView : tcv->trackViews() )
	{
		if( trackView != nullptr && trackView->getTrack() == sourceTrack )
		{
			sourceView = trackView;
			break;
		}
	}

	if( sourceView == nullptr || !tcv->isCollapsedGroupHeader( sourceView ) )
	{
		return;
	}

	// In the Pattern Editor every track holds one clip per pattern laid out
	// one bar apart, so absolute times of different patterns can overlap.
	// Only the peer clip belonging to the same pattern may be mirrored.
	const bool patternContext = sourceClip != nullptr && sourceClip->isInPattern();
	int sourceClipNum = -1;
	if( sourceClip != nullptr )
	{
		const Track::clipVector& sourceClips = sourceTrack->getClips();
		for( std::size_t i = 0; i < sourceClips.size(); ++i )
		{
			if( sourceClips[i] == sourceClip )
			{
				sourceClipNum = static_cast<int>( i );
				break;
			}
		}
	}

	for( gui::TrackView* trackView : tcv->trackViews() )
	{
		if( trackView == nullptr )
		{
			continue;
		}
		Track* track = trackView->getTrack();
		if( track == nullptr || track == sourceTrack
			|| track->groupId() != groupId )
		{
			continue;
		}
		for( Clip* clip : track->getClips() )
		{
			if( patternContext && sourceClipNum >= 0
				&& track->getClipNum( clip ) != sourceClipNum )
			{
				continue;
			}
			if( auto* midiClip = dynamic_cast<MidiClip*>( clip ) )
			{
				m_midiClips.push_back( midiClip );
			}
			else if( auto* automationClip = dynamic_cast<AutomationClip*>( clip ) )
			{
				m_automationClips.push_back( automationClip );
			}
		}
	}

	m_active = !m_midiClips.empty() || !m_automationClips.empty();
}


void Mirror::addCheckPoint() const
{
	if( m_active && m_tcv != nullptr && m_tcv->model() != nullptr )
	{
		m_tcv->model()->addJournalCheckPoint();
	}
}


void Mirror::moveBy( tick_t delta ) const
{
	if( !m_active || delta == 0 || !m_range.valid )
	{
		return;
	}

	for( MidiClip* clip : m_midiClips )
	{
		if( clip == nullptr )
		{
			continue;
		}
		for( Note* note : clip->notes() )
		{
			if( note == nullptr
				|| !inRange( m_range, absoluteTick( clip, note->pos().getTicks() ) ) )
			{
				continue;
			}
			note->setPos( std::max<tick_t>( 0, note->pos().getTicks() + delta ) );
		}
		clip->rearrangeAllNotes();
		clip->updateLength();
		clip->dataChanged();
	}

	for( AutomationClip* clip : m_automationClips )
	{
		if( clip == nullptr )
		{
			continue;
		}
		const tick_t origin = clipOrigin( clip );
		clip->shiftNodesInRange( TimePos( m_range.start - origin ),
			TimePos( m_range.end - origin ), delta );
	}
}


void Mirror::resizeBy( tick_t lengthDelta ) const
{
	if( !m_active || lengthDelta == 0 || !m_range.valid )
	{
		return;
	}

	for( MidiClip* clip : m_midiClips )
	{
		if( clip == nullptr )
		{
			continue;
		}
		for( Note* note : clip->notes() )
		{
			if( note == nullptr
				|| !inRange( m_range, absoluteTick( clip, note->pos().getTicks() ) ) )
			{
				continue;
			}
			note->setLength( TimePos( std::max<tick_t>(
				1, note->length().getTicks() + lengthDelta ) ) );
		}
		clip->updateLength();
		clip->dataChanged();
	}
}


void Mirror::shiftAfter( tick_t absoluteFrontier, tick_t delta ) const
{
	if( !m_active || delta == 0 )
	{
		return;
	}

	for( MidiClip* clip : m_midiClips )
	{
		if( clip == nullptr )
		{
			continue;
		}
		for( Note* note : clip->notes() )
		{
			if( note == nullptr
				|| absoluteTick( clip, note->pos().getTicks() ) < absoluteFrontier )
			{
				continue;
			}
			note->setPos( std::max<tick_t>( 0, note->pos().getTicks() + delta ) );
		}
		clip->rearrangeAllNotes();
		clip->updateLength();
		clip->dataChanged();
	}

	for( AutomationClip* clip : m_automationClips )
	{
		if( clip != nullptr )
		{
			clip->shiftNodesAfter( TimePos( absoluteFrontier - clipOrigin( clip ) ),
				delta );
		}
	}
}


void Mirror::knife( tick_t absPos1, int key1, tick_t absPos2, int key2,
					bool deleteShortEnds, tick_t laterDelta ) const
{
	// A horizontal line does not cut anything (same rule as
	// MidiClip::splitNotesAlongLine), so automation is left alone too.
	if( !m_active || key1 == key2 )
	{
		return;
	}

	for( MidiClip* clip : m_midiClips )
	{
		if( clip == nullptr )
		{
			continue;
		}
		const tick_t origin = clipOrigin( clip );
		// The caller already recorded one container-level checkpoint.
		clip->saveJournallingState( false );
		clip->splitNotesAlongLine( clip->notes(),
			TimePos( absPos1 - origin ), key1,
			TimePos( absPos2 - origin ), key2, deleteShortEnds );
		clip->restoreJournallingState();
	}

	for( AutomationClip* clip : m_automationClips )
	{
		if( clip == nullptr )
		{
			continue;
		}
		const AutomationClip::timeMap& map = clip->getTimeMap();
		if( map.isEmpty() )
		{
			continue;
		}
		const tick_t cut = absPos1 - clipOrigin( clip );
		// Nothing to split before the first node or after the last one.
		if( cut < 0 || cut >= map.lastKey() )
		{
			continue;
		}
		clip->splitAt( TimePos( cut ), laterDelta );
	}
}


void Mirror::duplicate( tick_t offset ) const
{
	if( !m_active || offset == 0 || !m_range.valid )
	{
		return;
	}

	for( MidiClip* clip : m_midiClips )
	{
		if( clip == nullptr )
		{
			continue;
		}

		// Collect first: adding notes resizes the clip's note vector.
		std::vector<Note> copies;
		for( Note* note : clip->notes() )
		{
			if( note == nullptr
				|| !inRange( m_range, absoluteTick( clip, note->pos().getTicks() ) ) )
			{
				continue;
			}
			Note copy( *note );
			copy.setPos( std::max<tick_t>( 0, note->pos().getTicks() + offset ) );
			copies.push_back( copy );
		}
		for( const Note& copy : copies )
		{
			clip->addNote( copy, false );
		}
		clip->rearrangeAllNotes();
		clip->updateLength();
	}

	for( AutomationClip* clip : m_automationClips )
	{
		if( clip == nullptr )
		{
			continue;
		}
		const tick_t origin = clipOrigin( clip );
		clip->duplicateNodesInRange( TimePos( m_range.start - origin ),
			TimePos( m_range.end - origin ), offset );
	}
}

} // namespace GroupEdit

} // namespace lmms

/*
 * ProjectJournal.cpp - implementation of ProjectJournal
 *
 * Copyright (c) 2006-2014 Tobias Doerffel <tobydox/at/users.sourceforge.net>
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

#include <cstdlib>
#include <QDomElement>

#include "ProjectJournal.h"
#include "Engine.h"
#include "JournallingObject.h"
#include "lmms_math.h"
#include "Song.h"
#include "AutomationClip.h"
#include "Track.h"
#include "TrackContainer.h"

namespace lmms
{

//! Avoid clashes between loaded IDs (have the bit cleared)
//! and newly created IDs (have the bit set)
static const int EO_ID_MSB = 1 << 23;

const int ProjectJournal::MAX_UNDO_STATES = 100; // TODO: make this configurable in settings

ProjectJournal::ProjectJournal() :
	m_joIDs(),
	m_undoCheckPoints(),
	m_redoCheckPoints(),
	m_journalling( false )
{
}




void ProjectJournal::undo()
{
	while( !m_undoCheckPoints.isEmpty() )
	{
		CheckPoint c = m_undoCheckPoints.pop();
		JournallingObject *jo = m_joIDs[c.joID];

		if( jo )
		{
			DataFile curState( DataFile::Type::JournalData );
			jo->saveState( curState, curState.content() );
			m_redoCheckPoints.push( CheckPoint( c.joID, curState ) );

			bool prev = isJournalling();
			setJournalling( false );
			jo->restoreState( c.data.content().firstChildElement() );
			setJournalling( prev );
			Engine::getSong()->setModified();

			// loading AutomationClip connections correctly
			if (!c.data.content().elementsByTagName("automationclip").isEmpty())
			{
				AutomationClip::resolveAllIDs();
			}
			break;
		}
	}
}



void ProjectJournal::redo()
{
	while( !m_redoCheckPoints.isEmpty() )
	{
		CheckPoint c = m_redoCheckPoints.pop();
		JournallingObject *jo = m_joIDs[c.joID];

		if( jo )
		{
			DataFile curState( DataFile::Type::JournalData );
			jo->saveState( curState, curState.content() );
			m_undoCheckPoints.push( CheckPoint( c.joID, curState ) );

			bool prev = isJournalling();
			setJournalling( false );
			jo->restoreState( c.data.content().firstChildElement() );
			setJournalling( prev );
			Engine::getSong()->setModified();
			break;
		}
	}
}

bool ProjectJournal::canUndo() const
{
	return !m_undoCheckPoints.isEmpty();
}

bool ProjectJournal::canRedo() const
{
	return !m_redoCheckPoints.isEmpty();
}



void ProjectJournal::addJournalCheckPoint( JournallingObject *jo )
{
	// Destroying a detached track changes model values (e.g. MidiPort clears
	// its readable/writable models). Those changes must not be journalled:
	// the objects are being torn down and re-entering the pending deletion
	// used to delete the same track twice.
	if( !isJournalling() || m_clearingPendingTrackDeletion )
	{
		return;
	}

	// A newer undoable action makes an older pending track deletion
	// impossible to undo in order: drop it for good.
	clearPendingTrackDeletion();
	m_redoCheckPoints.clear();

	DataFile dataFile( DataFile::Type::JournalData );
	jo->saveState( dataFile, dataFile.content() );

	m_undoCheckPoints.push( CheckPoint( jo->id(), dataFile ) );
	if( m_undoCheckPoints.size() > MAX_UNDO_STATES )
	{
		m_undoCheckPoints.remove( 0, m_undoCheckPoints.size() - MAX_UNDO_STATES );
	}
}


void ProjectJournal::setPendingTrackDeletion( TrackContainer* container, Track* track, int index )
{
	clearPendingTrackDeletion();
	m_pendingTrackDeletion = PendingTrackDeletion{ container, track, index };
}


bool ProjectJournal::hasPendingTrackDeletion() const
{
	return m_pendingTrackDeletion && m_pendingTrackDeletion->track.data() != nullptr;
}


bool ProjectJournal::undoPendingTrackDeletion()
{
	if ( !hasPendingTrackDeletion() )
	{
		m_pendingTrackDeletion.reset();
		return false;
	}

	const PendingTrackDeletion deletion = *m_pendingTrackDeletion;
	m_pendingTrackDeletion.reset();

	// Re-adding the track re-creates its views through the trackAdded signal.
	deletion.container->addTrack( deletion.track.data(), deletion.index );
	return true;
}


void ProjectJournal::clearPendingTrackDeletion()
{
	if( !m_pendingTrackDeletion )
	{
		return;
	}

	// Reset the pending entry before deleting the track. The destructor can
	// change model values and call back into the journal; the re-entrant call
	// must not see (and delete) the same track again.
	const PendingTrackDeletion pending = *m_pendingTrackDeletion;
	m_pendingTrackDeletion.reset();

	Track* track = pending.track.data();
	if( !track )
	{
		return;
	}

	const bool wasClearing = m_clearingPendingTrackDeletion;
	m_clearingPendingTrackDeletion = true;
	delete track;
	m_clearingPendingTrackDeletion = wasClearing;
}


jo_id_t ProjectJournal::allocID(JournallingObject* obj)
{
	jo_id_t id = generateId();
	m_unregisteredIds.erase(id);
	m_joIDs[id] = obj;
	return id;
}

jo_id_t ProjectJournal::generateId()
{
	jo_id_t id;
	for (jo_id_t tid = fastRand();
		m_joIDs.contains(id = tid % EO_ID_MSB | EO_ID_MSB) || m_unregisteredIds.contains(id);
		tid++) {}
	m_unregisteredIds.insert(id);
	return id;
}

void ProjectJournal::reallocID( const jo_id_t _id, JournallingObject * _obj )
{
	//printf("realloc %d %d\n", _id, _obj );
//	if( m_joIDs.contains( _id ) )
	{
		m_unregisteredIds.erase(_id);
		m_joIDs[_id] = _obj;
	}
}




jo_id_t ProjectJournal::idToSave( jo_id_t id )
{
	return id & ~EO_ID_MSB;
}

jo_id_t ProjectJournal::idFromSave( jo_id_t id )
{
	return id | EO_ID_MSB;
}




void ProjectJournal::clearJournal()
{
	clearPendingTrackDeletion();
	m_undoCheckPoints.clear();
	m_redoCheckPoints.clear();

	for( JoIdMap::Iterator it = m_joIDs.begin(); it != m_joIDs.end(); )
	{
		if( it.value() == nullptr )
		{
			it = m_joIDs.erase( it );
		}
		else
		{
			++it;
		}
	}
}

void ProjectJournal::stopAllJournalling()
{
	for( JoIdMap::Iterator it = m_joIDs.begin(); it != m_joIDs.end(); ++it)
	{
		if( it.value() != nullptr )
		{
			it.value()->setJournalling(false);
		}
	}
	setJournalling(false);
}



} // namespace lmms

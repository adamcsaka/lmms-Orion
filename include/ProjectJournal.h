/*
 * ProjectJournal.h - declaration of class ProjectJournal
 *
 * Copyright (c) 2006-2010 Tobias Doerffel <tobydox/at/users.sourceforge.net>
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

#ifndef LMMS_PROJECT_JOURNAL_H
#define LMMS_PROJECT_JOURNAL_H

#include <QHash>
#include <QList>
#include <QPointer>
#include <QStack>
#include <QString>
#include <optional>
#include <set>

#include "LmmsTypes.h"
#include "DataFile.h"


namespace lmms
{


class JournallingObject;
class Track;
class TrackContainer;


//! @warning many parts of this class may be rewritten soon
class ProjectJournal
{
public:
	static const int MAX_UNDO_STATES;

	ProjectJournal();
	virtual ~ProjectJournal() = default;

	void undo();
	void redo();

	bool canUndo() const;
	bool canRedo() const;

	//! One entry of the undo timeline, for the history panel.
	struct HistoryEntry
	{
		quint64 sequence = 0;
		QString label;
		bool undone = false; //!< true while the action sits on the redo stack
	};

	//! Past entries (oldest first) followed by undone entries (next redo first).
	QList<HistoryEntry> history() const;
	//! Undo everything down to and including the entry \a sequence.
	bool undoTo( quint64 sequence );
	//! Redo everything up to and including the entry \a sequence.
	bool redoTo( quint64 sequence );

	void addJournalCheckPoint( JournallingObject *jo );

	//! Keeps a detached track on top of the undo stack, so that its deletion
	//! can be undone with the next Ctrl+Z. Replaces any previous pending one.
	void setPendingTrackDeletion( TrackContainer* container, Track* track, int index );
	bool hasPendingTrackDeletion() const;
	//! True when \a track is the detached track kept alive for the next undo.
	bool isTrackPendingDeletion( const Track* track ) const;
	//! Restores the pending track (undo). Returns true if there was one.
	bool undoPendingTrackDeletion();
	//! Drops the pending track for good, deleting it.
	void clearPendingTrackDeletion();

	bool isJournalling() const
	{
		return m_journalling;
	}

	void setJournalling( const bool _on )
	{
		m_journalling = _on;
	}

	// alloc new ID and register object _obj to it
	jo_id_t allocID( JournallingObject * _obj );

	//Create a new id without registering any object
	jo_id_t generateId();

	// if there's already something known about ID _id, but it is currently
	// unused (e.g. after jouralling object was deleted), register object
	// _obj to this id
	void reallocID( const jo_id_t _id, JournallingObject * _obj );

	// make ID _id unused, but keep all global journalling information
	// (order of journalling entries etc.) referring to _id - needed for
	// restoring a journalling object later
	void freeID( const jo_id_t _id )
	{
		reallocID( _id, nullptr );
	}

	//! hack, not used when saving a file
	static jo_id_t idToSave( jo_id_t id );
	//! hack, not used when loading a savefile
	static jo_id_t idFromSave( jo_id_t id );

	void clearJournal();
	void stopAllJournalling();
	JournallingObject * journallingObject( const jo_id_t _id )
	{
		if( m_joIDs.contains( _id ) )
		{
			return m_joIDs[_id];
		}
		return nullptr;
	}


private:
	using JoIdMap = QHash<jo_id_t, JournallingObject*>;

	struct CheckPoint
	{
		CheckPoint( jo_id_t initID = 0, const DataFile& initData = DataFile( DataFile::Type::JournalData ),
			quint64 initSequence = 0, const QString& initLabel = QString() ) :
			joID( initID ),
			data( initData ),
			sequence( initSequence ),
			label( initLabel )
		{
		}
		jo_id_t joID;
		DataFile data;
		//! Stable id of the action this checkpoint belongs to.
		quint64 sequence = 0;
		//! Human readable name captured when the checkpoint was created.
		QString label;
	} ;
	using CheckPointStack = QStack<CheckPoint>;

	struct PendingTrackDeletion
	{
		TrackContainer* container = nullptr;
		QPointer<Track> track;
		int index = -1;
	};

	JoIdMap m_joIDs;
	std::set<jo_id_t> m_unregisteredIds;
	std::optional<PendingTrackDeletion> m_pendingTrackDeletion;
	//! True while the detached track kept for undo is being destroyed. Its
	//! destructor changes model values, which must not journal or re-enter
	//! the pending deletion.
	bool m_clearingPendingTrackDeletion = false;

	CheckPointStack m_undoCheckPoints;
	CheckPointStack m_redoCheckPoints;
	quint64 m_nextCheckPointSequence = 1;

	bool m_journalling;

} ;


} // namespace lmms

#endif // LMMS_PROJECT_JOURNAL_H

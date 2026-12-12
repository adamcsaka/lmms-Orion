/*
 * TrackContainer.h - base-class for all track-containers like Song-Editor,
 *                    Pattern Editor...
 *
 * Copyright (c) 2004-2009 Tobias Doerffel <tobydox/at/users.sourceforge.net>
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

#ifndef LMMS_TRACK_CONTAINER_H
#define LMMS_TRACK_CONTAINER_H

#include <QReadWriteLock>

#include "Track.h"
#include "JournallingObject.h"

namespace lmms
{

class AutomationClip;
class InstrumentTrack;

namespace gui
{

class TrackContainerView;

}


class LMMS_EXPORT TrackContainer : public Model, public JournallingObject
{
	Q_OBJECT
public:
	using TrackList = std::vector<Track*>;
	enum class Type
	{
		Pattern,
		Song
	} ;

	TrackContainer();
	~TrackContainer() override;

	void saveSettings( QDomDocument & _doc, QDomElement & _parent ) override;

	void loadSettings( const QDomElement & _this ) override;

	int countTracks( Track::Type _tt = Track::Type::Count ) const;


	//! Adds a track at the end, or at \a index when it is valid.
	void addTrack( Track * _track, int index = -1 );
	void removeTrack( Track * _track );
	void moveTrack(Track* track, int indexTo);

	virtual void updateAfterTrackAdd();

	void clearAllTracks();
	int removeUnusedAutomationTracks();

	const TrackList & tracks() const
	{
		return m_tracks;
	}

	bool isEmpty() const;

	static const QString classNodeName()
	{
		return "trackcontainer";
	}

	inline void setType( Type newType )
	{
		m_TrackContainerType = newType;
	}

	inline Type type() const
	{
		return m_TrackContainerType;
	}

	//! Fills \a values with the automated values at \a time. Reusing the map
	//! avoids a fresh allocation on the audio thread.
	virtual void automatedValuesAt(TimePos time, int clipNum, AutomatedValueMap& values) const;

	AutomatedValueMap automatedValuesAt(TimePos time, int clipNum = -1) const
	{
		AutomatedValueMap values;
		automatedValuesAt(time, clipNum, values);
		return values;
	}

signals:
	void trackAdded( lmms::Track * _track );
	void trackRemoved();
	void trackMoved();

protected:
	static void automatedValuesFromTracks(const TrackList &tracks, TimePos timeStart,
		int clipNum, AutomatedValueMap& values);

	static AutomatedValueMap automatedValuesFromTracks(const TrackList &tracks,
		TimePos timeStart, int clipNum = -1)
	{
		AutomatedValueMap values;
		automatedValuesFromTracks(tracks, timeStart, clipNum, values);
		return values;
	}

	mutable QReadWriteLock m_tracksMutex;

private:
	TrackList m_tracks;

	Type m_TrackContainerType;


	friend class gui::TrackContainerView;
	friend class Track;

} ;

} // namespace lmms

#endif // LMMS_TRACK_CONTAINER_H

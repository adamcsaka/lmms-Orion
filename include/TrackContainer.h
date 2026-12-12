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

#include <QHash>
#include <QReadWriteLock>

#include "Track.h"
#include "JournallingObject.h"

namespace lmms
{

class AutomationClip;
class InstrumentTrack;


//! Reusable target for automation values.
/*! The audio thread fills this once per tick. Keys are kept between passes and
 *  marked with a generation stamp, so a steady pass updates the existing QMap
 *  nodes in place instead of clearing the map and reinserting every node. Keys
 *  that were not touched in a pass are removed in endPass(). */
class LMMS_EXPORT AutomatedValueBuffer
{
public:
	AutomatedValueMap& values() { return m_values; }
	const AutomatedValueMap& values() const { return m_values; }

	void beginPass()
	{
		++m_generation;
		if( m_generation == 0 ) // wrapped around
		{
			m_seen.clear();
			m_generation = 1;
		}
	}

	void set( AutomatableModel* model, float value )
	{
		m_values[model] = value;
		m_seen[model] = m_generation;
	}

	void endPass()
	{
		for( auto it = m_values.begin(); it != m_values.end(); )
		{
			if( m_seen.value( it.key(), 0 ) != m_generation ) { it = m_values.erase( it ); }
			else { ++it; }
		}
	}

private:
	AutomatedValueMap m_values;
	QHash<AutomatableModel*, quint64> m_seen;
	quint64 m_generation = 0;
};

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

	//! Fills \a values with the automated values at \a time. The caller owns
	//! the buffer and must call beginPass()/endPass() around the call.
	virtual void automatedValuesAt(TimePos time, int clipNum, AutomatedValueBuffer& values) const;

	AutomatedValueMap automatedValuesAt(TimePos time, int clipNum = -1) const
	{
		AutomatedValueBuffer buffer;
		buffer.beginPass();
		automatedValuesAt(time, clipNum, buffer);
		buffer.endPass();
		return buffer.values();
	}

signals:
	void trackAdded( lmms::Track * _track );
	void trackRemoved();
	void trackMoved();

protected:
	static void automatedValuesFromTracks(const TrackList &tracks, TimePos timeStart,
		int clipNum, AutomatedValueBuffer& values);

	static AutomatedValueMap automatedValuesFromTracks(const TrackList &tracks,
		TimePos timeStart, int clipNum = -1)
	{
		AutomatedValueBuffer buffer;
		buffer.beginPass();
		automatedValuesFromTracks(tracks, timeStart, clipNum, buffer);
		buffer.endPass();
		return buffer.values();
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

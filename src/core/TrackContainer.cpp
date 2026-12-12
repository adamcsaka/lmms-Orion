/*
 * TrackContainer.cpp - implementation of base class for all trackcontainers
 *                      like Song-Editor, Pattern Editor...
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


#include <QCoreApplication>
#include <QProgressDialog>
#include <QDomElement>
#include <QWriteLocker>

#include <algorithm>
#include <array>

#include "AutomationClip.h"
#include "embed.h"
#include "TrackContainer.h"
#include "PatternClip.h"
#include "PatternStore.h"
#include "PatternTrack.h"
#include "Song.h"

#include "GuiApplication.h"
#include "MainWindow.h"
#include "TextFloat.h"

namespace lmms
{

namespace
{

constexpr int AutomationScratchDepth = 8;

//! Per-thread, per-nesting-level buffers for the automation pass. Reusing them
//! removes the heap allocations from every audio tick.
struct AutomationScratch
{
	Track::clipVector clips;
	AutomatedValueBuffer patternValues;
};

thread_local std::array<AutomationScratch, AutomationScratchDepth> s_automationScratch;
thread_local int s_automationDepth = 0;

//! Gives the current nesting level its own scratch buffers, so a pattern clip
//! evaluated from inside a song automation pass cannot clobber the outer one.
class AutomationScratchGuard
{
public:
	AutomationScratchGuard() : m_index( s_automationDepth++ ) {}
	~AutomationScratchGuard() { --s_automationDepth; }

	AutomationScratch& scratch()
	{
		return s_automationScratch[std::min( m_index, AutomationScratchDepth - 1 )];
	}

private:
	int m_index;
};

} // namespace


TrackContainer::TrackContainer() :
	Model( nullptr ),
	JournallingObject(),
	m_tracksMutex(),
	m_tracks()
{
}




TrackContainer::~TrackContainer()
{
	clearAllTracks();
}




void TrackContainer::saveSettings( QDomDocument & _doc, QDomElement & _this )
{
	_this.setTagName( classNodeName() );
	_this.setAttribute( "type", nodeName() );

	// save settings of each track
	m_tracksMutex.lockForRead();
	for (const auto& track : m_tracks)
	{
		track->saveState(_doc, _this);
	}
	m_tracksMutex.unlock();
}




void TrackContainer::loadSettings( const QDomElement & _this )
{
	bool journalRestore = _this.parentNode().nodeName() == "journaldata";
	if( journalRestore )
	{
		clearAllTracks();
	}

	static QProgressDialog * pd = nullptr;
	bool was_null = ( pd == nullptr );
	if (!journalRestore && gui::getGUI() != nullptr)
	{
		if( pd == nullptr )
		{
			pd = new QProgressDialog( tr( "Loading project..." ),
						tr( "Cancel" ), 0,
						Engine::getSong()->getLoadingTrackCount(),
						gui::getGUI()->mainWindow());
			pd->setWindowModality( Qt::ApplicationModal );
			pd->setWindowTitle( tr( "Please wait..." ) );
			pd->show();
		}
	}

	QDomNode node = _this.firstChild();
	while( !node.isNull() )
	{
		if( pd != nullptr )
		{
			pd->setValue( pd->value() + 1 );
			QCoreApplication::instance()->processEvents(
						QEventLoop::AllEvents, 100 );
			if( pd->wasCanceled() )
			{
				if (gui::getGUI() != nullptr)
				{
					gui::TextFloat::displayMessage( tr( "Loading cancelled" ),
					tr( "Project loading was cancelled." ),
					embed::getIconPixmap( "project_file", 24, 24 ),
					2000 );
				}
				Engine::getSong()->loadingCancelled();
				break;
			}
		}

		if( node.isElement() &&
			!node.toElement().attribute( "metadata" ).toInt() )
		{
			QString trackName = node.toElement().hasAttribute( "name" ) ?
						node.toElement().attribute( "name" ) :
						node.firstChild().toElement().attribute( "name" );
			if( pd != nullptr )
			{
				pd->setLabelText( tr("Loading Track %1 (%2/Total %3)").arg( trackName ).
						  arg( pd->value() + 1 ).arg( Engine::getSong()->getLoadingTrackCount() ) );
			}
			Track::create( node.toElement(), this );
		}
		node = node.nextSibling();
	}

	if( pd != nullptr )
	{
		if( was_null )
		{
			delete pd;
			pd = nullptr;
		}
	}
}




int TrackContainer::countTracks( Track::Type _tt ) const
{
	int cnt = 0;
	m_tracksMutex.lockForRead();
	for (const auto& track : m_tracks)
	{
		if (track->type() == _tt || _tt == Track::Type::Count)
		{
			++cnt;
		}
	}
	m_tracksMutex.unlock();
	return( cnt );
}




void TrackContainer::addTrack( Track * _track, int index )
{
	if( _track->type() != Track::Type::HiddenAutomation )
	{
		_track->lock();
		m_tracksMutex.lockForWrite();
		if( index >= 0 && index <= static_cast<int>( m_tracks.size() ) )
		{
			m_tracks.insert( m_tracks.begin() + index, _track );
		}
		else
		{
			m_tracks.push_back( _track );
		}
		m_tracksMutex.unlock();
		_track->unlock();
		emit trackAdded( _track );
	}
}




void TrackContainer::removeTrack( Track * _track )
{
	// need a read locker to ensure that m_tracks doesn't change after reading index.
	//   After checking that index != -1, we need to upgrade the lock to a write locker before changing m_tracks.
	//   But since Qt offers no function to promote a read lock to a write lock, we must start with the write locker.
	QWriteLocker lockTracksAccess(&m_tracksMutex);
	auto it = std::find(m_tracks.begin(), m_tracks.end(), _track);
	if (it != m_tracks.end())
	{
		// If the track is solo, all other tracks are muted. Change this before removing the solo track:
		if (_track->isSolo()) {
			_track->setSolo(false);
		}
		m_tracks.erase(it);
		lockTracksAccess.unlock();

		if( Engine::getSong() )
		{
			Engine::getSong()->setModified();
		}
		emit trackRemoved();
	}
}

void TrackContainer::moveTrack(Track* track, int indexTo)
{
	m_tracks.erase(std::find(m_tracks.begin(), m_tracks.end(), track));
	m_tracks.insert(m_tracks.begin() + indexTo, track);

	emit trackMoved();
}



void TrackContainer::updateAfterTrackAdd()
{
}




void TrackContainer::clearAllTracks()
{
	//m_tracksMutex.lockForWrite();
	while (!m_tracks.empty())
	{
		delete m_tracks.front();
	}
	//m_tracksMutex.unlock();
}




int TrackContainer::removeUnusedAutomationTracks()
{
	int removedCount = 0;
	std::vector<Track*> toDelete;

	m_tracksMutex.lockForRead();
	for (Track* t : m_tracks)
	{
		if (t->type() == Track::Type::Automation)
		{
			bool hasContent = false;
			for (int c = 0; c < t->numOfClips(); ++c)
			{
				auto clip = t->getClip(c);
				if (!clip)
				{
					continue;
				}
				auto ac = dynamic_cast<AutomationClip*>(clip);
				if (ac)
				{
					if (!ac->objects().empty() || !ac->getTimeMap().isEmpty())
					{
						hasContent = true;
						break;
					}
				}
				else
				{
					hasContent = true;
					break;
				}
			}
			if (!hasContent)
			{
				toDelete.push_back(t);
			}
		}
	}
	m_tracksMutex.unlock();

	for (Track* t : toDelete)
	{
		delete t;
		++removedCount;
	}

	if (removedCount > 0 && Engine::getSong())
	{
		Engine::getSong()->setModified();
	}

	return removedCount;
}




bool TrackContainer::isEmpty() const
{
	for (const auto& track : m_tracks)
	{
		if (!track->getClips().empty())
		{
			return false;
		}
	}
	return true;
}



void TrackContainer::automatedValuesAt(TimePos time, int clipNum, AutomatedValueBuffer& values) const
{
	automatedValuesFromTracks(tracks(), time, clipNum, values);
}


void TrackContainer::automatedValuesFromTracks(const TrackList &tracks, TimePos time, int clipNum,
	AutomatedValueBuffer& valueBuffer)
{
	AutomationScratchGuard scratchGuard;
	AutomationScratch& scratch = scratchGuard.scratch();
	Track::clipVector& clips = scratch.clips;
	clips.clear();

	for (Track* track: tracks)
	{
		if (track->isMuted()) {
			continue;
		}

		switch(track->type())
		{
		case Track::Type::Automation:
		case Track::Type::HiddenAutomation:
		case Track::Type::Pattern:
			if (clipNum < 0) {
				track->getClipsInRange(clips, 0, time);
			} else {
				Q_ASSERT(track->numOfClips() > clipNum);
				clips.push_back(track->getClip(clipNum));
			}
		default:
			break;
		}
	}

	Q_ASSERT(std::is_sorted(clips.begin(), clips.end(), Clip::comparePosition));

	for(Clip* clip : clips)
	{
		if (clip->isMuted() || clip->startPosition() > time) {
			continue;
		}

		if (auto* p = dynamic_cast<AutomationClip *>(clip))
		{
			if (! p->hasAutomation()) {
				continue;
			}
			TimePos relTime = time - p->startPosition() - p->startTimeOffset();
			if (p->isInPattern() && p->length() > 0) {
				relTime = relTime % p->length();
			} else if (!p->isInPattern()) {
				relTime = std::min(static_cast<int>(relTime), p->length() - p->startTimeOffset());
			}
			float value = p->valueAt(relTime);

			for (AutomatableModel* model : p->objects())
			{
				valueBuffer.set(model, value);
			}
		}
		else if (auto* pattern = dynamic_cast<PatternClip*>(clip))
		{
			auto patIndex = dynamic_cast<class PatternTrack*>(pattern->getTrack())->patternIndex();
			auto patStore = Engine::patternStore();

			TimePos patTime = time - clip->startPosition();
			patTime = std::min(patTime, clip->length());
			patTime = patTime % (patStore->lengthOfPattern(patIndex) * TimePos::ticksPerBar());

			scratch.patternValues.beginPass();
			patStore->automatedValuesAt(patTime, patIndex, scratch.patternValues);
			scratch.patternValues.endPass();
			for (auto it = scratch.patternValues.values().cbegin();
				it != scratch.patternValues.values().cend(); ++it)
			{
				// override old values, pattern track with the highest index takes precedence
				valueBuffer.set(it.key(), it.value());
			}
		}
		else
		{
			continue;
		}
	}
};


} // namespace lmms

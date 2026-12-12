/*
 * TrackContainerView.cpp - view-component for TrackContainer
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

#include "TrackContainerView.h"


#include <QLayout>
#include <QScrollBar>
#include <QWheelEvent>

#include "TrackContainer.h"
#include "AudioEngine.h"
#include "DataFile.h"
#include "MainWindow.h"
#include "FileBrowser.h"
#include "ImportFilter.h"
#include "Instrument.h"
#include "InstrumentTrack.h"
#include "InstrumentTrackView.h"
#include "InstrumentTrackWindow.h"
#include "PatternTrack.h"
#include "ProjectJournal.h"
#include "Song.h"
#include "StringPairDrag.h"
#include "TrackView.h"
#include "GuiApplication.h"
#include "PluginFactory.h"

namespace lmms
{

using namespace std;


InstrumentLoaderThread::InstrumentLoaderThread( QObject *parent, InstrumentTrack *it, QString name ) :
	QThread( parent ),
	m_it( it ),
	m_name( name )
{
	m_containerThread = thread();
}




void InstrumentLoaderThread::run()
{
	Instrument *i = m_it->loadInstrument(m_name, nullptr,
										 true /*always DnD*/);
	if (i)
	{
		QObject *parent = i->parent();
		i->setParent( 0 );
		i->moveToThread( m_containerThread );
		i->setParent( parent );
	}
}

namespace gui
{

TrackContainerView::TrackContainerView( TrackContainer * _tc ) :
	QWidget(),
	ModelView( nullptr, this ),
	JournallingObject(),
	SerializingObjectHook(),
	m_currentPosition( 0, 0 ),
	m_tc( _tc ),
	m_trackViews(),
	m_scrollArea( new scrollArea( this ) ),
	m_ppb( DEFAULT_PIXELS_PER_BAR ),
	m_rubberBand( new RubberBand( m_scrollArea ) )
{
	m_tc->setHook( this );
	//keeps the direction of the widget, undepended on the locale
	setLayoutDirection( Qt::LeftToRight );

	// The main layout - by default it only contains the scroll area,
	// but SongEditor uses the layout to add a TimeLineWidget on top
	auto layout = new QVBoxLayout(this);
	layout->setContentsMargins(0, 0, 0, 0);
	layout->setSpacing( 0 );
	layout->addWidget( m_scrollArea );

	// The widget that will contain all TrackViews
	auto scrollContent = new QWidget;
	m_scrollLayout = new QVBoxLayout( scrollContent );
	m_scrollLayout->setContentsMargins(0, 0, 0, 0);
	m_scrollLayout->setSpacing( 0 );
	m_scrollLayout->setSizeConstraint( QLayout::SetMinAndMaxSize );

	m_scrollArea->setWidget( scrollContent );
	m_scrollArea->setWidgetResizable(true);

	m_scrollArea->show();
	m_rubberBand->hide();
	m_rubberBand->setEnabled( false );

	setAcceptDrops( true );

	connect( Engine::getSong(), SIGNAL(timeSignatureChanged(int,int)),
						this, SLOT(realignTracks()));
	connect( m_tc, SIGNAL(trackAdded(lmms::Track*)),
			this, SLOT(createTrackView(lmms::Track*)),
			Qt::QueuedConnection );
}




TrackContainerView::~TrackContainerView()
{
	while( !m_trackViews.empty() )
	{
		delete m_trackViews.takeLast();
	}
}





void TrackContainerView::saveSettings( QDomDocument & _doc,
							QDomElement & _this )
{
	MainWindow::saveWidgetState( this, _this );
}




void TrackContainerView::loadSettings( const QDomElement & _this )
{
	MainWindow::restoreWidgetState( this, _this );
}




TrackView * TrackContainerView::addTrackView( TrackView * _tv )
{
	m_trackViews.push_back( _tv );
	m_scrollLayout->addWidget( _tv );
	connect(this, &TrackContainerView::positionChanged,
		_tv->getTrackContentWidget(), &TrackContentWidget::changePosition);
	realignTracks();
	return( _tv );
}




void TrackContainerView::removeTrackView( TrackView * _tv )
{
	int index = m_trackViews.indexOf( _tv );
	if( index != -1 )
	{
		if( m_selectedTrackViews.remove( _tv ) != 0 || m_selectionAnchor == index )
		{
			emit trackSelectionChanged();
		}
		if( m_selectionAnchor == index )
		{
			m_selectionAnchor = -1;
		}
		else if( m_selectionAnchor > index )
		{
			--m_selectionAnchor;
		}
		m_trackViews.removeAt( index );

		disconnect(_tv->getTrackContentWidget());
		m_scrollLayout->removeWidget( _tv );

		realignTracks();
		if( Engine::getSong() )
		{
			Engine::getSong()->setModified();
		}
	}
}




void TrackContainerView::moveTrackView( TrackView * trackView, int indexTo )
{
	// Can't move out of bounds
	if ( indexTo >= m_trackViews.size() || indexTo < 0 ) { return; }

	// Does not need to move to itself
	int indexFrom = m_trackViews.indexOf( trackView );
	if ( indexFrom == indexTo ) { return; }

	PatternTrack::swapPatternTracks( trackView->getTrack(),
			m_trackViews[indexTo]->getTrack() );

	m_tc->moveTrack(trackView->getTrack(), indexTo);

	m_scrollLayout->removeWidget( trackView );
	m_scrollLayout->insertWidget( indexTo, trackView );

	m_trackViews.move( indexFrom, indexTo );

	realignTracks();
}




void TrackContainerView::moveTrackViewUp( TrackView * trackView )
{
	int index = m_trackViews.indexOf( trackView );

	moveTrackView( trackView, index - 1 );
}




void TrackContainerView::moveTrackViewDown( TrackView * trackView )
{
	int index = m_trackViews.indexOf( trackView );

	moveTrackView( trackView, index + 1 );
}

void TrackContainerView::scrollToTrackView( TrackView * _tv )
{
	if (!m_trackViews.contains(_tv))
	{
		qWarning("TrackContainerView::scrollToTrackView: TrackView is not owned by this");
	}
	else
	{
		int currentScrollTop = m_scrollArea->verticalScrollBar()->value();
		int scrollAreaHeight = m_scrollArea->size().height();
		int trackViewTop = _tv->pos().y();
		int trackViewBottom = trackViewTop + _tv->size().height();

		// displayed_location = widget_location - currentScrollTop
		// want to make sure that the widget top has displayed location > 0,
		// and widget bottom < scrollAreaHeight
		// trackViewTop - scrollY > 0 && trackViewBottom - scrollY < scrollAreaHeight
		// therefore scrollY < trackViewTop && scrollY > trackViewBottom - scrollAreaHeight
		int newScroll = std::max( trackViewBottom-scrollAreaHeight, std::min(currentScrollTop, trackViewTop) );
		m_scrollArea->verticalScrollBar()->setValue(newScroll);
	}
}




void TrackContainerView::realignTracks()
{
	for (const auto& trackView : m_trackViews)
	{
		trackView->setVisible(!isTrackViewCollapsed(trackView));
		trackView->update();
	}

	emit tracksRealigned();
}




TrackView * TrackContainerView::createTrackView( Track * _t )
{
	//m_tc->addJournalCheckPoint();

	// Avoid duplicating track views
	for (const auto& trackView : m_trackViews)
	{
		if (trackView->getTrack() == _t) { return trackView; }
	}

	return _t->createView( this );
}




void TrackContainerView::deleteTrackView( TrackView * _tv )
{
	if( _tv == nullptr )
	{
		return;
	}

	Track * t = _tv->getTrack();
	if( t == nullptr )
	{
		removeTrackView( _tv );
		delete _tv;
		return;
	}

	int index = -1;
	const TrackContainer::TrackList& tracks = m_tc->tracks();
	const auto it = std::find( tracks.begin(), tracks.end(), t );
	if( it != tracks.end() )
	{
		index = static_cast<int>( std::distance( tracks.begin(), it ) );
	}

	Engine::audioEngine()->requestChangeInModel();

	// Keep the track around so Ctrl+Z can bring it back. The journal drops it
	// for good as soon as another undoable action happens. This also covers
	// pattern tracks: as long as the track object stays alive its pattern
	// index and clips stay valid, so the container does not have to be
	// rebuilt to undo the deletion.
	const bool keepForUndo = Engine::projectJournal() != nullptr;
	if( keepForUndo )
	{
		// Registered before the view dies: PatternTrackView checks this to
		// leave the pattern's clip views alone while the deletion is undoable.
		Engine::projectJournal()->setPendingTrackDeletion( m_tc, t, index );
	}

	removeTrackView( _tv );
	delete _tv;

	m_tc->removeTrack( t );

	if( !keepForUndo )
	{
		delete t;
	}
	Engine::audioEngine()->doneChangeInModel();
}




const TrackView * TrackContainerView::trackViewAt( const int _y ) const
{
	const int abs_y = _y + m_scrollArea->verticalScrollBar()->value();
	int y_cnt = 0;

//	debug code
//	qDebug( "abs_y %d", abs_y );

	for (const auto& trackView : m_trackViews)
	{
		if (isTrackViewCollapsed(trackView)) { continue; }
		const int y_cnt1 = y_cnt;
		y_cnt += trackView->height();
		if (abs_y >= y_cnt1 && abs_y < y_cnt) { return trackView; }
	}
	return( nullptr );
}




bool TrackContainerView::allowRubberband() const
{
	return( false );
}




bool TrackContainerView::knifeMode() const
{
	return false;
}




void TrackContainerView::setPixelsPerBar( int ppb )
{
	m_ppb = ppb;

	// tell all TrackContentWidgets to update their background tile pixmap
	for (const auto& trackView : m_trackViews)
	{
		trackView->getTrackContentWidget()->updateBackground();
	}
}




void TrackContainerView::clearAllTracks()
{
	m_selectedTrackViews.clear();
	m_selectionAnchor = -1;
	while( !m_trackViews.empty() )
	{
		TrackView * tv = m_trackViews.takeLast();
		Track * t = tv->getTrack();
		delete tv;
		delete t;
	}
}




void TrackContainerView::dragEnterEvent( QDragEnterEvent * _dee )
{
	StringPairDrag::processDragEnterEvent( _dee,
		QString( "presetfile,pluginpresetfile,samplefile,instrument,"
				"importedproject,soundfontfile,patchfile,vstpluginfile,projectfile,"
				"track_%1,track_%2" ).
						arg( static_cast<int>(Track::Type::Instrument) ).
						arg( static_cast<int>(Track::Type::Sample) ) );
}




void TrackContainerView::stopRubberBand()
{
	m_rubberBand->hide();
	m_rubberBand->setEnabled( false );
}




void TrackContainerView::dropEvent( QDropEvent * _de )
{
	QString type = StringPairDrag::decodeKey( _de );
	QString value = StringPairDrag::decodeValue( _de );
	if( type == "instrument" )
	{
		auto it = dynamic_cast<InstrumentTrack*>(Track::create(Track::Type::Instrument, m_tc));
		auto ilt = new InstrumentLoaderThread(this, it, value);
		connect(ilt, &QThread::finished, this, [this, it]() {
			for (TrackView* tv : trackViews())
			{
				if (tv && tv->getTrack() == it)
				{
					if (auto itv = dynamic_cast<InstrumentTrackView*>(tv))
					{
						itv->getInstrumentTrackWindow()->toggleVisibility(true);
					}
					break;
				}
			}
		});
		connect(ilt, &QThread::finished, ilt, &QObject::deleteLater);
		ilt->start();
		_de->accept();
	}
	else if( type == "samplefile" || type == "pluginpresetfile"
		|| type == "soundfontfile" || type == "vstpluginfile"
		|| type == "patchfile" )
	{
		auto it = dynamic_cast<InstrumentTrack*>(Track::create(Track::Type::Instrument, m_tc));
		PluginFactory::PluginInfoAndKey piakn =
			getPluginFactory()->pluginSupportingExtension(FileItem::extension(value));
		Instrument * i = it->loadInstrument(piakn.info.name(), &piakn.key);
		i->loadFile( value );
		//it->toggledInstrumentTrackButton( true );
		_de->accept();
	}
	else if( type == "presetfile" )
	{
		DataFile dataFile( value );
		auto it = dynamic_cast<InstrumentTrack*>(Track::create(Track::Type::Instrument, m_tc));
		it->loadPreset(dataFile.content().toElement());

		//it->toggledInstrumentTrackButton( true );
		_de->accept();
	}
	else if( type == "importedproject" )
	{
		ImportFilter::import( value, m_tc );
		_de->accept();
	}

	else if( type == "projectfile")
	{
		if( getGUI()->mainWindow()->mayChangeProject(true) )
		{
			Engine::getSong()->loadProject( value );
		}
		_de->accept();
	}

	else if( type.left( 6 ) == "track_" )
	{
		DataFile dataFile( value.toUtf8() );
		Track::create( dataFile.content().firstChild().toElement(), m_tc );
		_de->accept();
	}
}




RubberBand *TrackContainerView::rubberBand() const
{
	return m_rubberBand;
}




TrackContainerView::scrollArea::scrollArea( TrackContainerView * _parent ) :
	QScrollArea( _parent ),
	m_trackContainerView( _parent )
{
	setFrameStyle( QFrame::NoFrame );
	setHorizontalScrollBarPolicy( Qt::ScrollBarAlwaysOff );
}




void TrackContainerView::scrollArea::wheelEvent( QWheelEvent * _we )
{
	// always pass wheel-event to parent-widget (song-editor
	// pattern-editor etc.) because they might want to use it for zooming
	// or scrolling left/right if a modifier-key is pressed, otherwise
	// they do not accept it and we pass it up to QScrollArea
	m_trackContainerView->wheelEvent( _we );
	if( !_we->isAccepted() )
	{
		QScrollArea::wheelEvent( _we );
	}
}




unsigned int TrackContainerView::totalHeightOfTracks() const
{
	unsigned int heightSum = 0;
	for (auto & trackView : m_trackViews)
	{
		if (isTrackViewCollapsed(trackView)) { continue; }
		heightSum += trackView->getTrack()->getHeight();
	}
	return heightSum;
}


// -- multi track selection -------------------------------------

bool TrackContainerView::isTrackViewSelected(const TrackView* tv) const
{
	return tv && m_selectedTrackViews.contains(const_cast<TrackView*>(tv));
}

void TrackContainerView::setTrackViewSelected(TrackView* tv, bool selected)
{
	if (!tv || !m_trackViews.contains(tv)) { return; }
	if (selected)
	{
		m_selectedTrackViews.insert(tv);
	}
	else
	{
		m_selectedTrackViews.remove(tv);
	}
	emit trackSelectionChanged();
}

void TrackContainerView::selectOnlyTrackView(TrackView* tv)
{
	const auto previous = m_selectedTrackViews;
	m_selectedTrackViews.clear();
	m_selectionAnchor = -1;
	if (tv && m_trackViews.contains(tv))
	{
		m_selectedTrackViews.insert(tv);
		m_selectionAnchor = m_trackViews.indexOf(tv);
	}
	if (previous != m_selectedTrackViews)
	{
		emit trackSelectionChanged();
	}
}

void TrackContainerView::selectTrackViewRange(TrackView* from, TrackView* to)
{
	const int i1 = m_trackViews.indexOf(from);
	const int i2 = m_trackViews.indexOf(to);
	if (i1 < 0 || i2 < 0) { return; }

	const int lo = std::min(i1, i2);
	const int hi = std::max(i1, i2);
	m_selectedTrackViews.clear();
	for (int i = lo; i <= hi; ++i)
	{
		m_selectedTrackViews.insert(m_trackViews[i]);
	}
	emit trackSelectionChanged();
}

QList<TrackView*> TrackContainerView::selectedTrackViews() const
{
	QList<TrackView*> out;
	for (auto* tv : m_trackViews)
	{
		if (m_selectedTrackViews.contains(tv)) { out.append(tv); }
	}
	return out;
}

void TrackContainerView::clearTrackSelection()
{
	if (m_selectedTrackViews.isEmpty() && m_selectionAnchor < 0) { return; }
	m_selectedTrackViews.clear();
	m_selectionAnchor = -1;
	emit trackSelectionChanged();
}

// -- track groups ----------------------------------------------

int TrackContainerView::nextGroupId() const
{
	int maxId = 0;
	for (const auto* t : m_tc->tracks())
	{
		maxId = std::max(maxId, t->groupId());
	}
	return maxId + 1;
}

bool TrackContainerView::isGroupCollapsed(int groupId) const
{
	return groupId > 0 && m_collapsedGroups.contains(groupId);
}

void TrackContainerView::setGroupCollapsed(int groupId, bool collapsed)
{
	if (groupId <= 0) { return; }
	if (collapsed)
	{
		m_collapsedGroups.insert(groupId);
	}
	else
	{
		m_collapsedGroups.remove(groupId);
	}
	realignTracks();
}

bool TrackContainerView::isTrackViewCollapsed(const TrackView* tv) const
{
	const int gid = tv->getTrack()->groupId();
	if (!isGroupCollapsed(gid)) { return false; }
	// Keep the first member of the group visible as the collapse header.
	for (const auto* v : m_trackViews)
	{
		if (v->getTrack()->groupId() == gid)
		{
			return v != tv;
		}
	}
	return false;
}

bool TrackContainerView::isCollapsedGroupHeader(const TrackView* tv) const
{
	const int gid = tv->getTrack()->groupId();
	return gid > 0 && isGroupCollapsed(gid) && !isTrackViewCollapsed(tv);
}

int TrackContainerView::collapsedGroupMemberCount(int groupId) const
{
	int count = 0;
	for (const auto* t : m_tc->tracks())
	{
		if (t->groupId() == groupId) { ++count; }
	}
	return count;
}

} // namespace gui


} // namespace lmms

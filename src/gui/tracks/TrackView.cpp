/*
 * TrackView.cpp - implementation of TrackView class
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


#include "TrackView.h"

#include <QApplication>
#include <QHBoxLayout>
#include <QMouseEvent>
#include <QPainter>
#include <QStyleOption>


#include "AudioEngine.h"
#include "AutomatableButton.h"
#include "ConfigManager.h"
#include "DataFile.h"
#include "DeprecationHelper.h"
#include "Engine.h"
#include "FadeButton.h"
#include "StringPairDrag.h"
#include "Track.h"
#include "TrackContainer.h"
#include "TrackGrip.h"
#include "TrackContainerView.h"
#include "ClipView.h"


namespace lmms::gui
{

TrackView::TrackView(Track* track, TrackContainerView* tcv)
	: QWidget(tcv->contentWidget())
	, ModelView(nullptr, this)
	, m_track(track)
	, m_trackContainerView(tcv)
	, m_trackOperationsWidget(this)
	, m_trackSettingsWidget(this)
	, m_trackContentWidget(this)
{
	setAutoFillBackground( true );
	QPalette pal;
	pal.setColor( backgroundRole(), QColor( 32, 36, 40 ) );
	setPalette( pal );

	m_trackSettingsWidget.setAutoFillBackground( true );

	auto layout = new QHBoxLayout(this);
	layout->setContentsMargins(0, 0, 0, 0);
	layout->setSpacing( 0 );
	layout->addWidget( &m_trackOperationsWidget );
	layout->addWidget( &m_trackSettingsWidget );
	layout->addWidget( &m_trackContentWidget, 1 );
	setFixedHeight( m_track->getHeight() );

	resizeEvent( nullptr );

	setAcceptDrops( true );
	setAttribute( Qt::WA_DeleteOnClose, true );


	connect( m_track, SIGNAL(destroyedTrack()), this, SLOT(close()));
	connect( m_track,
		SIGNAL(clipAdded(lmms::Clip*)),
			this, SLOT(createClipView(lmms::Clip*)),
			Qt::QueuedConnection );

	connect( &m_track->m_mutedModel, SIGNAL(dataChanged()),
			&m_trackContentWidget, SLOT(update()));

	connect(&m_track->m_mutedModel, SIGNAL(dataChanged()),
			this, SLOT(muteChanged()));

	connect( &m_track->m_soloModel, SIGNAL(dataChanged()),
			m_track, SLOT(toggleSolo()), Qt::DirectConnection );

	// A collapsed group header represents the whole group: its mute and solo
	// buttons drive every member of the group.
	connect( &m_track->m_mutedModel, &AutomatableModel::dataChanged, this, [this]() {
		if( !m_trackContainerView->isCollapsedGroupHeader( this ) ) { return; }
		const int gid = m_track->groupId();
		if( gid <= 0 ) { return; }
		const bool muted = m_track->m_mutedModel.value();
		for( Track* t : m_track->trackContainer()->tracks() )
		{
			if( t != m_track && t->groupId() == gid ) { t->setMuted( muted ); }
		}
	} );
	connect( &m_track->m_soloModel, &AutomatableModel::dataChanged, this, [this]() {
		if( !m_trackContainerView->isCollapsedGroupHeader( this ) ) { return; }
		const int gid = m_track->groupId();
		if( gid <= 0 ) { return; }
		const bool solo = m_track->m_soloModel.value();
		const auto tracks = m_track->trackContainer()->tracks();

		Track::setGroupSoloPropagation( true );
		for( Track* t : tracks )
		{
			if( t != m_track && t->groupId() == gid ) { t->m_soloModel.setValue( solo ); }
		}
		Track::setGroupSoloPropagation( false );

		if( solo )
		{
			// The exclusive-solo pass muted every other track, group members
			// included. A soloed group has to stay audible.
			for( Track* t : tracks )
			{
				if( t->groupId() == gid ) { t->setMuted( false ); }
			}
		}
		else
		{
			bool anySolo = false;
			for( Track* t : tracks ) { if( t->m_soloModel.value() ) { anySolo = true; break; } }
			if( !anySolo ) { m_track->toggleSolo(); }
		}
	} );
	
	auto trackGrip = m_trackOperationsWidget.getTrackGrip();
	connect(trackGrip, &TrackGrip::grabbed, this, &TrackView::onTrackGripGrabbed);
	connect(trackGrip, &TrackGrip::released, this, &TrackView::onTrackGripReleased);

	// Translucent overlay drawn on top of the whole track row to visualize
	// multi-track selection and group membership. Transparent for mouse events.
	m_selectionOverlay = new QWidget(this);
	m_selectionOverlay->setAttribute(Qt::WA_TransparentForMouseEvents);
	m_selectionOverlay->hide();

	connect(m_trackContainerView, &TrackContainerView::trackSelectionChanged,
			this, [this]() { updateSelectionOverlay(); });
	connect(m_track, &Track::groupChanged,
			this, [this]() { updateSelectionOverlay(); });
	connect(m_track, &Track::colorChanged,
			this, [this]() { updateSelectionOverlay(); });

	// create views for already existing clips
	for (const auto& clip : m_track->m_clips)
	{
		createClipView(clip);
	}

	m_trackContainerView->addTrackView( this );
	updateSelectionOverlay();
}




void TrackView::resizeEvent( QResizeEvent * re )
{
	if( ConfigManager::inst()->value( "ui",
					  "compacttrackbuttons" ).toInt() )
	{
		m_trackOperationsWidget.setFixedSize( TRACK_OP_WIDTH_COMPACT, height() - 1 );
		m_trackSettingsWidget.setFixedSize( DEFAULT_SETTINGS_WIDGET_WIDTH_COMPACT, height() - 1 );
	}
	else
	{
		m_trackOperationsWidget.setFixedSize( TRACK_OP_WIDTH, height() - 1 );
		m_trackSettingsWidget.setFixedSize( DEFAULT_SETTINGS_WIDGET_WIDTH, height() - 1 );
	}

	m_trackContentWidget.setFixedHeight( height() );

	if (m_selectionOverlay)
	{
		m_selectionOverlay->setGeometry(rect());
		m_selectionOverlay->raise();
	}
}




void TrackView::update()
{
	m_trackContentWidget.update();
	if( !m_trackContainerView->fixedClips() )
	{
		m_trackContentWidget.changePosition();
	}
	QWidget::update();
}




QMenu * TrackView::createMixerMenu(QString title, QString newMixerLabel)
{
	Q_UNUSED(title)
	Q_UNUSED(newMixerLabel)
	return nullptr;
}




bool TrackView::close()
{
	m_trackContainerView->removeTrackView( this );
	return QWidget::close();
}




void TrackView::modelChanged()
{
	m_track = castModel<Track>();
	Q_ASSERT( m_track != nullptr );
	connect( m_track, SIGNAL(destroyedTrack()), this, SLOT(close()));
	m_trackOperationsWidget.m_muteBtn->setModel( &m_track->m_mutedModel );
	m_trackOperationsWidget.m_soloBtn->setModel( &m_track->m_soloModel );
	ModelView::modelChanged();
	setFixedHeight( m_track->getHeight() );
}




void TrackView::dragEnterEvent( QDragEnterEvent * dee )
{
	StringPairDrag::processDragEnterEvent( dee, "track_" +
					QString::number( static_cast<int>(m_track->type()) ) );
}




void TrackView::dropEvent( QDropEvent * de )
{
	QString type = StringPairDrag::decodeKey( de );
	QString value = StringPairDrag::decodeValue( de );
	if( type == ( "track_" + QString::number( static_cast<int>(m_track->type()) ) ) )
	{
		// value contains our XML-data so simply create a
		// DataFile which does the rest for us...
		DataFile dataFile( value.toUtf8() );
		Engine::audioEngine()->requestChangeInModel();
		m_track->restoreState( dataFile.content().firstChild().toElement() );
		Engine::audioEngine()->doneChangeInModel();
		de->accept();
	}
}




void TrackView::mousePressEvent( QMouseEvent * me )
{
	const auto pos = position(me);

	// If previously dragged too small, restore on shift-leftclick
	if( height() < DEFAULT_TRACK_HEIGHT &&
		me->modifiers() & Qt::ShiftModifier &&
		me->button() == Qt::LeftButton )
	{
		setFixedHeight( DEFAULT_TRACK_HEIGHT );
		m_track->setHeight( DEFAULT_TRACK_HEIGHT );
	}


	int widgetTotal = ConfigManager::inst()->value( "ui",
							"compacttrackbuttons" ).toInt()==1 ?
		DEFAULT_SETTINGS_WIDGET_WIDTH_COMPACT + TRACK_OP_WIDTH_COMPACT :
		DEFAULT_SETTINGS_WIDGET_WIDTH + TRACK_OP_WIDTH;

	// Multi-track selection: clicks on the track head area.
	if (me->button() == Qt::LeftButton && pos.x() <= widgetTotal)
	{
		m_pressPos = me->pos();
		const auto mods = me->modifiers();
		if (mods & Qt::ControlModifier)
		{
			const bool wasSelected = m_trackContainerView->isTrackViewSelected(this);
			m_trackContainerView->setTrackViewSelected(this, !wasSelected);
			if (!wasSelected && m_trackContainerView->selectionAnchor() < 0)
			{
				m_trackContainerView->setSelectionAnchor(m_trackContainerView->trackViews().indexOf(this));
			}
			me->accept();
			return;
		}
		if (mods & Qt::ShiftModifier)
		{
			// Defer: a drag keeps the legacy track-resize gesture,
			// a plain click performs a range selection.
			m_pendingSelection = PendingSelection::Range;
			me->accept();
			return;
		}
		// Defer: a plain click selects only this track on release,
		// a vertical drag rubber-band selects a range of tracks.
		m_pendingSelection = PendingSelection::DragSelect;
		me->accept();
		return;
	}

	if (m_trackContainerView->allowRubberband() == true  && pos.x() > widgetTotal)
	{
		QWidget::mousePressEvent( me );
	}
	else if( me->button() == Qt::LeftButton )
	{
		if( me->modifiers() & Qt::ShiftModifier )
		{
			m_action = Action::Resize;
			QCursor::setPos(mapToGlobal(QPoint(pos.x(), height())));
			QApplication::setOverrideCursor(Qt::SizeVerCursor);
		}

		me->accept();
	}
	else
	{
		QWidget::mousePressEvent( me );
	}
}




void TrackView::mouseMoveEvent( QMouseEvent * me )
{
	const auto pos = position(me);

	if (m_pendingSelection == PendingSelection::Range &&
		(me->pos() - m_pressPos).manhattanLength() > 4)
	{
		// The shift+press became a drag: fall back to track resizing.
		m_pendingSelection = PendingSelection::None;
		m_action = Action::Resize;
		QCursor::setPos(mapToGlobal(QPoint(pos.x(), height())));
		QApplication::setOverrideCursor(Qt::SizeVerCursor);
	}

	if (m_pendingSelection == PendingSelection::DragSelect &&
		(me->pos() - m_pressPos).manhattanLength() > 4)
	{
		m_pendingSelection = PendingSelection::None;
		m_dragSelecting = true;
	}

	if (m_dragSelecting)
	{
		// Rubber-band selection over the track headers.
		const int yPos =
			m_trackContainerView->contentWidget()->mapFromGlobal(me->globalPosition().toPoint()).y();
		TrackView* under = const_cast<TrackView*>(m_trackContainerView->trackViewAt(yPos));
		if (under == nullptr)
		{
			// Clamp to the first/last track when the cursor leaves the list.
			const auto& views = m_trackContainerView->trackViews();
			if (!views.isEmpty())
			{
				under = (yPos < 0) ? views.first() : views.last();
			}
		}
		if (under != nullptr)
		{
			m_trackContainerView->selectTrackViewRange(this, under);
		}
		me->accept();
		return;
	}

	int widgetTotal = ConfigManager::inst()->value( "ui",
							"compacttrackbuttons" ).toInt()==1 ?
		DEFAULT_SETTINGS_WIDGET_WIDTH_COMPACT + TRACK_OP_WIDTH_COMPACT :
		DEFAULT_SETTINGS_WIDGET_WIDTH + TRACK_OP_WIDTH;
	if (m_trackContainerView->allowRubberband() == true && pos.x() > widgetTotal)
	{
		QWidget::mouseMoveEvent( me );
	}
	else if( m_action == Action::Move )
	{
		// look which track-widget the mouse-cursor is over
		const int yPos =
			m_trackContainerView->contentWidget()->mapFromGlobal(globalPosition(me)).y();
		const TrackView * trackAtY = m_trackContainerView->trackViewAt( yPos );

		// debug code
		//	qDebug( "y position %d", yPos );

		// a track-widget not equal to ourself?
		if( trackAtY != nullptr && trackAtY != this )
		{
			// then move us up/down there!
			if (pos.y() < 0)
			{
				m_trackContainerView->moveTrackViewUp( this );
			}
			else
			{
				m_trackContainerView->moveTrackViewDown( this );
			}
		}
	}
	else if( m_action == Action::Resize )
	{
		resizeToHeight(pos.y());
	}

	if( height() < DEFAULT_TRACK_HEIGHT )
	{
		setToolTip(m_track->m_name);
	}
}



void TrackView::mouseReleaseEvent( QMouseEvent * me )
{
	if (m_pendingSelection == PendingSelection::Range)
	{
		m_pendingSelection = PendingSelection::None;
		const int anchorIdx = m_trackContainerView->selectionAnchor();
		const auto& views = m_trackContainerView->trackViews();
		TrackView* anchor = (anchorIdx >= 0 && anchorIdx < views.size()) ? views[anchorIdx] : nullptr;
		if (anchor && anchor != this)
		{
			m_trackContainerView->selectTrackViewRange(anchor, this);
		}
		else
		{
			m_trackContainerView->selectOnlyTrackView(this);
		}
	}
	else if (m_pendingSelection == PendingSelection::DragSelect)
	{
		// Plain click without drag: single-track selection.
		m_pendingSelection = PendingSelection::None;
		m_trackContainerView->selectOnlyTrackView(this);
	}
	m_dragSelecting = false;
	m_action = Action::None;
	while( QApplication::overrideCursor() != nullptr )
	{
		QApplication::restoreOverrideCursor();
	}
	m_trackOperationsWidget.update();

	QWidget::mouseReleaseEvent( me );
}

void TrackView::wheelEvent(QWheelEvent* we)
{
	// Note: we add the values because one of them will be 0. If the alt modifier
	// is pressed x is non-zero and otherwise y.
	const int deltaY = we->angleDelta().x() + we->angleDelta().y();
	int const direction = deltaY < 0 ? -1 : 1;

	auto const modKeys = we->modifiers();
	int stepSize = modKeys == (Qt::ControlModifier | Qt::AltModifier) ? 1 : modKeys == (Qt::ShiftModifier | Qt::AltModifier) ? 5 : 0;

	if (stepSize != 0)
	{
		resizeToHeight(height() + stepSize * direction);
		we->accept();
		return;
	}
	we->ignore();
}




void TrackView::paintEvent( QPaintEvent * pe )
{
	QStyleOption opt;
	opt.initFrom( this );
	QPainter p( this );
	style()->drawPrimitive( QStyle::PE_Widget, &opt, &p, this );
}




void TrackView::createClipView( Clip * clip )
{
	ClipView * tv = clip->createView( this );
	if( clip->getSelectViewOnCreate() == true )
	{
		tv->setSelected( true );
	}
	clip->selectViewOnCreate( false );
}




void TrackView::muteChanged()
{
	FadeButton * indicator = getActivityIndicator();
	if (indicator) { setIndicatorMute(indicator, m_track->m_mutedModel.value()); }
}


void TrackView::onTrackGripGrabbed()
{
	m_action = Action::Move;
}

void TrackView::onTrackGripReleased()
{
	m_action = Action::None;
}



void TrackView::setIndicatorMute(FadeButton* indicator, bool muted)
{
	indicator->setMuted(muted);
}


void TrackView::resizeToHeight(int h)
{
	setFixedHeight(qMax<int>(h, MINIMAL_TRACK_HEIGHT));
	m_trackContainerView->realignTracks();
	m_track->setHeight(height());
}


void TrackView::updateSelectionOverlay()
{
	if (!m_selectionOverlay) { return; }

	if (m_trackContainerView->isTrackViewSelected(this))
	{
		m_selectionOverlay->setStyleSheet(QStringLiteral(
			"background-color: rgba(64, 140, 220, 40);"
			"border-left: 4px solid rgb(64, 140, 220);"));
	}
	else if (m_track->groupId() > 0)
	{
		// Stable tint per group id.
		const QColor gc = QColor::fromHsv((m_track->groupId() * 47) % 360, 140, 220);
		m_selectionOverlay->setStyleSheet(QStringLiteral(
			"background-color: rgba(%1, %2, %3, 26);"
			"border-left: 4px solid rgb(%1, %2, %3);")
				.arg(gc.red()).arg(gc.green()).arg(gc.blue()));
	}
	else
	{
		m_selectionOverlay->hide();
		return;
	}

	m_selectionOverlay->setGeometry(rect());
	m_selectionOverlay->show();
	m_selectionOverlay->raise();
}


} // namespace lmms::gui

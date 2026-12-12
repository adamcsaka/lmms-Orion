/*
 * PatternClipView.cpp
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

#include "PatternClipView.h"

#include <algorithm>
#include <limits>

#include <QApplication>
#include <QDomDocument>
#include <QMenu>
#include <QPainter>
#include <QSet>

#include "AutomationClip.h"
#include "AutomationTrack.h"
#include "Engine.h"
#include "GuiApplication.h"
#include "InstrumentTrack.h"
#include "JournallingObject.h"
#include "MainWindow.h"
#include "MidiClip.h"
#include "PatternClip.h"
#include "PatternStore.h"
#include "PatternTrack.h"
#include "RenameDialog.h"
#include "Song.h"
#include "TextFloat.h"
#include "TrackContainerView.h"
#include "TrackView.h"

namespace lmms::gui
{


PatternClipView::PatternClipView(Clip* _clip, TrackView* _tv) :
	ClipView( _clip, _tv ),
	m_patternClip(dynamic_cast<PatternClip*>(_clip)),
	m_paintPixmap()
{
	connect( _clip->getTrack(), SIGNAL(dataChanged()), 
			this, SLOT(update()));
	connect(Engine::patternStore(), &TrackContainer::trackAdded,
			this, &PatternClipView::update);
	connect(Engine::patternStore(), &TrackContainer::trackRemoved,
			this, &PatternClipView::update);
	connect(Engine::patternStore(), &TrackContainer::trackMoved,
			this, &PatternClipView::update);

	setStyle( QApplication::style() );
}

void PatternClipView::constructContextMenu(QMenu* _cm)
{
	auto a = new QAction(embed::getIconPixmap("pattern_track"), tr("Open in Pattern Editor"), _cm);
	_cm->insertAction( _cm->actions()[0], a );
	connect( a, SIGNAL(triggered(bool)),
			this, SLOT(openInPatternEditor()));
	_cm->insertSeparator( _cm->actions()[1] );
	_cm->addSeparator();
	_cm->addAction( embed::getIconPixmap( "reload" ), tr( "Reset name" ),
						this, SLOT(resetName()));
	_cm->addAction( embed::getIconPixmap( "edit_rename" ),
						tr( "Change name" ),
						this, SLOT(changeName()));
	_cm->addAction( embed::getIconPixmap( "edit_copy" ),
						tr( "Explode Pattern into Song Editor tracks" ),
						this, SLOT(explodePatternIntoSong()));
}




void PatternClipView::mouseDoubleClickEvent(QMouseEvent*)
{
	if (m_trackView->trackContainerView()->knifeMode()) { return; }

	openInPatternEditor();
}




void PatternClipView::paintEvent(QPaintEvent*)
{
	QPainter painter( this );

	if( !needsUpdate() )
	{
		painter.drawPixmap( 0, 0, m_paintPixmap );
		return;
	}

	setNeedsUpdate( false );

	if (m_paintPixmap.isNull() || m_paintPixmap.size() != size())
	{
		m_paintPixmap = QPixmap(size());
	}

	QPainter p( &m_paintPixmap );

	QLinearGradient lingrad( 0, 0, 0, height() );
	QColor c = getColorForDisplay( painter.background().color() );
	
	lingrad.setColorAt( 0, c.lighter( 130 ) );
	lingrad.setColorAt( 1, c.lighter( 70 ) );

	// paint a black rectangle under the clip to prevent glitches with transparent backgrounds
	p.fillRect( rect(), QColor( 0, 0, 0 ) );

	// 64-bit: with configurable/unlimited pattern lengths the strip width can
	// exceed the int range.
	const qint64 pixelsPerPattern = static_cast<qint64>(static_cast<double>(Engine::patternStore()->lengthOfPattern(m_patternClip->patternIndex())) * pixelsPerBar());
	qint64 offset = static_cast<qint64>(static_cast<double>(m_patternClip->startTimeOffset()) * (pixelsPerBar() / TimePos::ticksPerBar()))
			% pixelsPerPattern;
	if (offset < 2) {
		offset += pixelsPerPattern;
	}

	if( gradient() )
	{
		p.fillRect( rect(), lingrad );
	}
	else
	{
		p.fillRect( rect(), c );
	}

	// Draw notes

	const int patternIndex = static_cast<PatternTrack*>(m_patternClip->getTrack())->patternIndex();
	// Count the number of non-empty instrument tracks.
	// Only used midi tracks will be drawn, but empty tracks will still give a bit of empty space for padding.
	int numberInstrumentTracksUsed = 0;
	for (const auto& track : Engine::patternStore()->tracks())
	{
		const MidiClip* const mClip = dynamic_cast<MidiClip*>(track->getClip(patternIndex));
		if (mClip && mClip->notes().size() > 0)
		{
			numberInstrumentTracksUsed++;
		}
	}
	const auto totalTracks = Engine::patternStore()->tracks().size();
	const auto numberEmptyTracks = totalTracks - numberInstrumentTracksUsed;

	const float totalHeight = height() * (1.0f - 2 * m_verticalPadding);
	const float totalHeightForEmptyTracks = totalHeight * numberEmptyTracks / totalTracks * m_emptyTrackHeightRatio;
	const float totalHeightForTracks = totalHeight - totalHeightForEmptyTracks;

	const float trackHeight = numberInstrumentTracksUsed > 0
		? totalHeightForTracks / numberInstrumentTracksUsed
		: 0.f;
	const float emptyTrackHeight = numberEmptyTracks > 0
		? totalHeightForEmptyTracks / numberEmptyTracks
		: 0.f;

	const int verticalNoteSpacing = trackHeight * m_noteVerticalSpacing;
	const int horizontalNoteSpacing = pixelsPerBar() / TimePos::stepsPerBar() * m_noteHorizontalSpacing;

	// This pixmap is a batching optimization which draws notes into one vertical strip for tiling patterns.
	// For very long patterns the strip would be too large to allocate, so notes
	// are drawn directly for every visible repetition instead.
	constexpr qint64 maxPatternStripWidth = 65536;
	const bool useStripPixmap = pixelsPerPattern > 0 && pixelsPerPattern <= maxPatternStripWidth;

	QPixmap midiPatternPixmap;
	QPainter stripPainter;
	QPainter* notePainter = &p;
	if (useStripPixmap)
	{
		midiPatternPixmap = QPixmap(static_cast<int>(pixelsPerPattern), m_paintPixmap.height());
		midiPatternPixmap.fill(Qt::transparent);
		stripPainter.begin(&midiPatternPixmap);
		notePainter = &stripPainter;
	}

	notePainter->setPen(Qt::NoPen);
	const auto noteColor = QColor(m_noteColor.red(), m_noteColor.green(), m_noteColor.blue());
	notePainter->setBrush(QBrush(noteColor));

	TimePos longestLength(1);
	float lastY = height() * m_verticalPadding;
	for (const auto& track : Engine::patternStore()->tracks())
	{
		const MidiClip* const mClip = dynamic_cast<MidiClip*>(track->getClip(patternIndex));
		if (!mClip || mClip->notes().size() == 0)
		{
			lastY += emptyTrackHeight;
			continue;
		}

		longestLength = std::max(longestLength, mClip->length());
		for (const Note* note : mClip->notes())
		{
			const qint64 noteX = static_cast<qint64>(note->pos().getTicks()) * static_cast<double>(pixelsPerBar()) / TimePos::ticksPerBar();
			const QRect noteRect = QRect(
				static_cast<int>(useStripPixmap ? std::min<qint64>(noteX, pixelsPerPattern) : 0),
				lastY + verticalNoteSpacing / 2,
				std::max(1.0f, pixelsPerBar() / TimePos::stepsPerBar() - horizontalNoteSpacing),
				std::max(1.0f, trackHeight - verticalNoteSpacing)
			);
			const double noteOpacity = std::clamp(note->getVolume() / 100.0, 0.2, 1.0);
			if (useStripPixmap)
			{
				notePainter->setOpacity(noteOpacity);
				notePainter->drawRect(noteRect);
			}
			else
			{
				// Draw the note once per visible repetition of the pattern period.
				// Screen x positions are offset + hns/2 + noteX (mod pixelsPerPattern),
				// matching the tiled-pixmap path below.
				qint64 x = (offset + horizontalNoteSpacing / 2 + noteX) % pixelsPerPattern;
				p.setOpacity(noteOpacity);
				for (x -= pixelsPerPattern; x < width(); x += pixelsPerPattern)
				{
					if (x + noteRect.width() > 0)
					{
						p.drawRect(QRect(static_cast<int>(x), noteRect.y(), noteRect.width(), noteRect.height()));
					}
				}
			}
		}

		lastY += trackHeight;
	}

	p.setOpacity(1.0);

	if (useStripPixmap)
	{
		stripPainter.end();

		// Compare how long the longest clip view is compared to the underlying pattern. First +1 for ceiling, second +1 for possible previous bar.
		const int maxPossibleRepetitions = getClip()->length() / longestLength + 1 + 1;
		const qint64 tiledWidth = static_cast<qint64>(width()) + (maxPossibleRepetitions - 1) * pixelsPerPattern;
		p.drawTiledPixmap(
			static_cast<int>(offset + horizontalNoteSpacing / 2 - pixelsPerPattern), 0,
			static_cast<int>(std::min<qint64>(tiledWidth, std::numeric_limits<int>::max())), height(),
			midiPatternPixmap);
	}
	
	// bar lines
	const int lineSize = 3;

	p.setPen( c.darker( 200 ) );

	if (pixelsPerPattern > 0)
	{
		for (qint64 x = offset; x < width() - 2; x += pixelsPerPattern)
		{
			const int xi = static_cast<int>(x);
			p.drawLine( xi, BORDER_WIDTH, xi, BORDER_WIDTH + lineSize );
			p.drawLine( xi, rect().bottom() - ( BORDER_WIDTH + lineSize ),
			 	xi, rect().bottom() - BORDER_WIDTH );
		}
	}

	// clip name
	paintTextLabel(m_patternClip->name(), p);

	// inner border
	p.setPen( c.lighter( 130 ) );
	p.drawRect( 1, 1, rect().right() - BORDER_WIDTH,
		rect().bottom() - BORDER_WIDTH );	

	// outer border
	p.setPen( c.darker( 300 ) );
	p.drawRect( 0, 0, rect().right(), rect().bottom() );
	
	// draw the 'muted' pixmap only if the clip was manually muted
	if (m_patternClip->isMuted())
	{
		const int spacing = BORDER_WIDTH;
		const int size = 14;
		p.drawPixmap( spacing, height() - ( size + spacing ),
			embed::getIconPixmap( "muted", size, size ) );
	}
	
	if (m_marker)
	{
		p.setPen(markerColor());
		p.drawLine(m_markerPos, rect().bottom(), m_markerPos, rect().top());
	}
	
	p.end();
	
	painter.drawPixmap( 0, 0, m_paintPixmap );
}




void PatternClipView::openInPatternEditor()
{
	Engine::patternStore()->setCurrentPattern(m_patternClip->patternIndex());

	getGUI()->mainWindow()->togglePatternEditorWin(true);
}




void PatternClipView::resetName() { m_patternClip->setName(""); }




void PatternClipView::changeName()
{
	QString s = m_patternClip->name();
	RenameDialog rename_dlg( s );
	rename_dlg.exec();
	m_patternClip->setName(s);
}



void PatternClipView::update()
{
	setToolTip(m_patternClip->name());

	ClipView::update();
}




void PatternClipView::explodePatternIntoSong()
{
	if (!m_patternClip || !Engine::getSong() || !Engine::patternStore()) { return; }

	int patternIndex = m_patternClip->patternIndex();
	TimePos startPos = m_patternClip->startPosition();
	TimePos clipLength = m_patternClip->length();

	if (clipLength <= 0)
	{
		clipLength = Engine::patternStore()->lengthOfPattern(patternIndex);
	}
	if (clipLength <= 0) { return; }

	Song* song = Engine::getSong();
	PatternStore* ps = Engine::patternStore();

	int explodedTracksCount = 0;
	// Instrument tracks are matched by name. Consume each destination once so
	// several same-named pattern tracks do not all merge into the first one.
	QSet<Track*> usedInstrumentDests;

	for (Track* psTrack : ps->tracks())
	{
		if (patternIndex >= psTrack->numOfClips()) { continue; }
		Clip* srcClip = psTrack->getClip(patternIndex);
		if (!srcClip || srcClip->length() <= 0) { continue; }

		auto mc = dynamic_cast<MidiClip*>(srcClip);
		if (mc && mc->notes().empty()) { continue; }

		auto ac = dynamic_cast<AutomationClip*>(srcClip);
		if (ac && ac->objects().empty() && ac->getTimeMap().isEmpty()) { continue; }

		Track* destTrack = nullptr;

		// Match or create track in Song Editor
		if (psTrack->type() == Track::Type::Instrument)
		{
			for (Track* st : song->tracks())
			{
				if (st->type() == Track::Type::Instrument && st->name() == psTrack->name()
					&& !usedInstrumentDests.contains(st))
				{
					destTrack = st;
					break;
				}
			}
			if (!destTrack)
			{
				QDomDocument doc;
				QDomElement parent = doc.createElement("clonedtrack");
				QDomElement trackElement = doc.createElement("track");
				parent.appendChild(trackElement);
				psTrack->saveSettings(doc, trackElement);
				JournallingObject::replaceJournalIDs(parent);

				destTrack = Track::create(trackElement, song);
				if (destTrack)
				{
					while (destTrack->numOfClips() > 0)
					{
						delete destTrack->getClip(0);
					}
				}
			}
		}
		else if (psTrack->type() == Track::Type::Automation)
		{
			for (Track* st : song->tracks())
			{
				if (st->type() == Track::Type::Automation)
				{
					if (ac && !ac->objects().empty())
					{
						for (int c = 0; c < st->numOfClips(); ++c)
						{
							auto stAc = dynamic_cast<AutomationClip*>(st->getClip(c));
							if (stAc && !stAc->objects().empty() && stAc->objects().front() == ac->objects().front())
							{
								destTrack = st;
								break;
							}
						}
					}
					if (destTrack) break;
				}
			}
			if (!destTrack)
			{
				destTrack = Track::create(Track::Type::Automation, song);
				if (destTrack)
				{
					destTrack->setName(psTrack->name());
				}
			}
		}

		if (!destTrack) { continue; }
		if (psTrack->type() == Track::Type::Instrument)
		{
			usedInstrumentDests.insert(destTrack);
		}

		TimePos patternLen = srcClip->length();
		if (patternLen <= 0) { patternLen = DefaultTicksPerBar; }

		int repeats = clipLength.getTicks() / patternLen.getTicks();
		if (repeats < 1) { repeats = 1; }

		for (int r = 0; r < repeats; ++r)
		{
			TimePos repeatPos = startPos + (patternLen * r);
			Clip* newClip = destTrack->createClip(repeatPos);
			if (newClip)
			{
				Clip::copyStateTo(srcClip, newClip);
				newClip->movePosition(repeatPos);
				auto newAc = dynamic_cast<AutomationClip*>(newClip);
				if (newAc && ac)
				{
					for (auto obj : ac->objects())
					{
						if (obj)
						{
							newAc->addObject(obj);
						}
					}
				}
				emit newClip->dataChanged();
			}
		}

		++explodedTracksCount;
	}

	if (explodedTracksCount > 0)
	{
		m_patternClip->setMuted(true);
		emit m_patternClip->dataChanged();
		TextFloat::displayMessage(tr("Pattern Exploded"), tr("Pattern exploded into %1 Song Editor tracks.").arg(explodedTracksCount), embed::getIconPixmap("pattern_track"), 2500);
	}
}

} // namespace lmms::gui

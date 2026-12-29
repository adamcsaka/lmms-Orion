/*
 * TimeDisplayWidget.cpp - widget for displaying current playback time
 *
 * Copyright (c) 2014 Tobias Doerffel <tobydox/at/users.sourceforge.net>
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

#include <QContextMenuEvent>
#include <QInputDialog>
#include <QMenu>
#include <QMouseEvent>
#include <QWheelEvent>

#include "TimeDisplayWidget.h"
#include "GuiApplication.h"
#include "MainWindow.h"
#include "Engine.h"
#include "Song.h"


namespace lmms::gui
{

TimeDisplayWidget::TimeDisplayWidget() :
	QWidget(),
	m_displayMode( DisplayMode::MinutesSeconds ),
	m_spinBoxesLayout( this ),
	m_majorLCD( 4, this ),
	m_minorLCD( 2, this ),
	m_milliSecondsLCD( 3, this )
{
	m_spinBoxesLayout.setSpacing( 0 );
	m_spinBoxesLayout.setContentsMargins(0, 0, 0, 0);
	m_spinBoxesLayout.addWidget( &m_majorLCD );
	m_spinBoxesLayout.addWidget( &m_minorLCD );
	m_spinBoxesLayout.addWidget( &m_milliSecondsLCD );

	setMaximumHeight( 32 );

	setToolTip(tr("Time units"));

	// update labels of LCD spinboxes
	setDisplayMode( m_displayMode );

	// In bar/beat/tick mode the fields are editable: scrolling steps the
	// field under the cursor, double-click types a position, right-click
	// jumps/sets loop points.
	m_majorLCD.installEventFilter( this );
	m_minorLCD.installEventFilter( this );
	m_milliSecondsLCD.installEventFilter( this );

	connect( getGUI()->mainWindow(), SIGNAL(periodicUpdate()),
					this, SLOT(updateTime()));
}

void TimeDisplayWidget::setDisplayMode( DisplayMode displayMode )
{
	m_displayMode = displayMode;

	switch( m_displayMode )
	{
		case DisplayMode::MinutesSeconds:
			m_majorLCD.setLabel( tr( "MIN" ) );
			m_minorLCD.setLabel( tr( "SEC" ) );
			m_milliSecondsLCD.setLabel( tr( "MSEC" ) );
			break;

		case DisplayMode::BarsTicks:
			m_majorLCD.setLabel( tr( "BAR" ) );
			m_minorLCD.setLabel( tr( "BEAT" ) );
			m_milliSecondsLCD.setLabel( tr( "TICK" ) );
			break;

		default: break;
	}
}




void TimeDisplayWidget::updateTime()
{
	Song* s = Engine::getSong();

	switch( m_displayMode )
	{
		case DisplayMode::MinutesSeconds:
		{
			int msec = s->getMilliseconds();
			m_majorLCD.setValue(msec / 60000);
			m_minorLCD.setValue((msec / 1000) % 60);
			m_milliSecondsLCD.setValue(msec % 1000);
			break;
		}
		case DisplayMode::BarsTicks:
		{
			int tick = s->getPlayPos().getTicks();
			m_majorLCD.setValue((int)(tick / s->ticksPerBar()) + 1);
			m_minorLCD.setValue((tick % s->ticksPerBar()) /
						 (s->ticksPerBar() / s->getTimeSigModel().getNumerator() ) +1);
			m_milliSecondsLCD.setValue((tick % s->ticksPerBar()) %
							(s->ticksPerBar() / s->getTimeSigModel().getNumerator()));
			break;
		}
		default:
			break;
	}
}




void TimeDisplayWidget::mousePressEvent( QMouseEvent* mouseEvent )
{
	if( mouseEvent->button() == Qt::LeftButton )
	{
		if( m_displayMode == DisplayMode::MinutesSeconds )
		{
			setDisplayMode( DisplayMode::BarsTicks );
		}
		else
		{
			setDisplayMode( DisplayMode::MinutesSeconds );
		}
	}
}




int TimeDisplayWidget::lcdIndex( const QObject* obj ) const
{
	if( obj == &m_majorLCD ) { return 0; }
	if( obj == &m_minorLCD ) { return 1; }
	if( obj == &m_milliSecondsLCD ) { return 2; }
	return -1;
}




void TimeDisplayWidget::jumpTo( int ticks )
{
	auto* song = Engine::getSong();
	if( song == nullptr ) { return; }

	ticks = std::clamp( ticks, 0, MaxSongLength );
	song->setPlayPos( ticks, Song::PlayMode::Song );
	// Also move the "stopped" position so a later play starts here and the
	// song editor scrolls to the new position.
	if( !song->isPlaying() )
	{
		song->setPlayPos( ticks, Song::PlayMode::None );
	}
}




void TimeDisplayWidget::enterPosition()
{
	auto* song = Engine::getSong();
	if( song == nullptr ) { return; }

	const int tpb = song->ticksPerBar();
	const int numerator = song->getTimeSigModel().getNumerator();
	const int ticksPerBeat = std::max( 1, tpb / std::max( 1, numerator ) );
	const int tick = song->getPlayPos( Song::PlayMode::Song ).getTicks();

	const QString current = QString( "%1.%2.%3" )
		.arg( tick / tpb + 1 )
		.arg( ( tick % tpb ) / ticksPerBeat + 1 )
		.arg( ( tick % tpb ) % ticksPerBeat );

	bool ok = false;
	const QString text = QInputDialog::getText( this, tr( "Jump to position" ),
		tr( "Enter bar.beat.tick (1-based, e.g. 5.2.24):" ),
		QLineEdit::Normal, current, &ok );
	if( !ok || text.isEmpty() ) { return; }

	const QStringList parts = text.split( '.' );
	if( parts.size() != 3 ) { return; }

	bool barOk = false, beatOk = false, tickOk = false;
	const int bar = parts[0].toInt( &barOk );
	const int beat = parts[1].toInt( &beatOk );
	const int sub = parts[2].toInt( &tickOk );
	if( !barOk || !beatOk || !tickOk || bar < 1 || beat < 1 || sub < 0 )
	{
		return;
	}

	jumpTo( ( bar - 1 ) * tpb + ( beat - 1 ) * ticksPerBeat + sub );
}




bool TimeDisplayWidget::eventFilter( QObject* obj, QEvent* event )
{
	if( m_displayMode != DisplayMode::BarsTicks )
	{
		return QWidget::eventFilter( obj, event );
	}

	auto* song = Engine::getSong();
	if( song == nullptr )
	{
		return QWidget::eventFilter( obj, event );
	}

	const int field = lcdIndex( obj );
	if( field < 0 )
	{
		return QWidget::eventFilter( obj, event );
	}

	if( event->type() == QEvent::Wheel )
	{
		const auto* wheel = static_cast<QWheelEvent*>( event );
		int step = 1;
		if( field == 0 )
		{
			step = song->ticksPerBar();
		}
		else if( field == 1 )
		{
			step = std::max( 1, song->ticksPerBar()
				/ std::max( 1, song->getTimeSigModel().getNumerator() ) );
		}
		const int dir = wheel->angleDelta().y() > 0 ? 1 : -1;
		jumpTo( song->getPlayPos( Song::PlayMode::Song ).getTicks() + dir * step );
		return true;
	}

	if( event->type() == QEvent::MouseButtonDblClick )
	{
		enterPosition();
		return true;
	}

	if( event->type() == QEvent::ContextMenu )
	{
		auto* ctx = static_cast<QContextMenuEvent*>( event );
		auto& timeline = song->getTimeline( Song::PlayMode::Song );

		QMenu menu( this );
		menu.addAction( tr( "Jump to position..." ), this, &TimeDisplayWidget::enterPosition );

		menu.addSection( tr( "Loop" ) );
		const bool autoFit = timeline.loopAutoFit();
		auto* manualAction = menu.addAction( tr( "Automatic loop fit" ), [&timeline]( bool on )
		{
			timeline.setLoopAutoFitManual( !on );
		} );
		manualAction->setCheckable( true );
		manualAction->setChecked( !autoFit );

		const auto pos = song->getPlayPos( Song::PlayMode::Song );
		menu.addAction( tr( "Set loop begin here" ), [&timeline, pos]()
		{
			if( timeline.loopBegin() == timeline.loopEnd() )
			{
				timeline.setLoopEnd( pos + 4 * TimePos::ticksPerBar() );
			}
			timeline.setLoopBegin( pos );
			timeline.setLoopEnabled( true );
		} )->setEnabled( !autoFit );
		menu.addAction( tr( "Set loop end here" ), [&timeline, pos]()
		{
			if( timeline.loopBegin() == timeline.loopEnd() )
			{
				timeline.setLoopBegin( std::max( 0, pos.getTicks()
					- 4 * TimePos::ticksPerBar() ) );
			}
			timeline.setLoopEnd( pos );
			timeline.setLoopEnabled( true );
		} )->setEnabled( !autoFit );

		auto* loopAction = menu.addAction( tr( "Loop enabled" ), [&timeline]( bool on )
		{
			timeline.setLoopEnabled( on );
		} );
		loopAction->setCheckable( true );
		loopAction->setChecked( timeline.loopEnabled() );

		menu.exec( ctx->globalPos() );
		return true;
	}

	return QWidget::eventFilter( obj, event );
}

} // namespace lmms::gui
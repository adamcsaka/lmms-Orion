/*
 * ProfilerDialog.cpp - live view of the AudioEngineProfiler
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

#include "ProfilerDialog.h"

#include <QDialogButtonBox>
#include <QFileDialog>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QProgressBar>
#include <QPushButton>
#include <QTimer>
#include <QVBoxLayout>

#include <array>

#include "AudioEngine.h"
#include "AudioEngineProfiler.h"
#include "Engine.h"

namespace lmms::gui
{

namespace
{

QProgressBar* makeBar( QWidget* parent )
{
	auto* bar = new QProgressBar( parent );
	bar->setRange( 0, 100 );
	bar->setValue( 0 );
	bar->setFormat( QStringLiteral( "%v%" ) );
	return bar;
}

} // namespace


ProfilerDialog::ProfilerDialog( QWidget* parent ) :
	QDialog( parent )
{
	setWindowTitle( tr( "Profiling" ) );
	setAttribute( Qt::WA_DeleteOnClose );
	resize( 440, 280 );

	auto* layout = new QVBoxLayout( this );

	auto* totalBox = new QGroupBox( tr( "Audio CPU load" ), this );
	auto* totalLayout = new QHBoxLayout( totalBox );
	m_totalBar = makeBar( totalBox );
	m_totalLabel = new QLabel( QStringLiteral( "0%" ), totalBox );
	totalLayout->addWidget( m_totalBar, 1 );
	totalLayout->addWidget( m_totalLabel );
	layout->addWidget( totalBox );

	auto* stagesBox = new QGroupBox( tr( "Where the time goes" ), this );
	auto* grid = new QGridLayout( stagesBox );
	const std::array<QString, 4> stageNames{
		tr( "Notes and setup" ), tr( "Instruments" ), tr( "Effects" ), tr( "Mixing" ) };
	for( int i = 0; i < static_cast<int>( stageNames.size() ); ++i )
	{
		grid->addWidget( new QLabel( stageNames[i], stagesBox ), i, 0 );
		m_stageBars[i] = makeBar( stagesBox );
		grid->addWidget( m_stageBars[i], i, 1 );
	}
	layout->addWidget( stagesBox );

	auto* hint = new QLabel( tr( "Percentages refer to the time available for one audio period. "
		"Values above 100% mean the buffer was not ready in time." ), this );
	hint->setWordWrap( true );
	layout->addWidget( hint );

	auto* logRow = new QHBoxLayout;
	auto* logButton = new QPushButton( tr( "Log to file…" ), this );
	connect( logButton, &QPushButton::clicked, this, &ProfilerDialog::startLogging );
	logRow->addWidget( logButton );
	auto* stopButton = new QPushButton( tr( "Stop logging" ), this );
	connect( stopButton, &QPushButton::clicked, this, &ProfilerDialog::stopLogging );
	logRow->addWidget( stopButton );
	logRow->addStretch( 1 );
	layout->addLayout( logRow );

	m_logLabel = new QLabel( this );
	m_logLabel->setWordWrap( true );
	layout->addWidget( m_logLabel );

	auto* box = new QDialogButtonBox( QDialogButtonBox::Close, this );
	connect( box, &QDialogButtonBox::rejected, this, &QDialog::reject );
	layout->addWidget( box );

	m_timer = new QTimer( this );
	connect( m_timer, &QTimer::timeout, this, &ProfilerDialog::refresh );
	m_timer->start( 100 );

	updateLogLabel();
	refresh();
}


void ProfilerDialog::refresh()
{
	auto* engine = Engine::audioEngine();
	if( engine == nullptr ) { return; }

	const int total = engine->cpuLoad();
	m_totalBar->setValue( qBound( 0, total, 100 ) );
	m_totalLabel->setText( tr( "%1%" ).arg( total ) );

	using DetailType = AudioEngineProfiler::DetailType;
	const std::array<DetailType, 4> types{
		DetailType::NoteSetup, DetailType::Instruments, DetailType::Effects, DetailType::Mixing };
	for( int i = 0; i < static_cast<int>( types.size() ); ++i )
	{
		m_stageBars[i]->setValue( qBound( 0, engine->detailLoad( types[i] ), 100 ) );
	}
}


void ProfilerDialog::startLogging()
{
	auto* engine = Engine::audioEngine();
	if( engine == nullptr ) { return; }

	const QString file = QFileDialog::getSaveFileName( this, tr( "Save profiling log" ),
		m_logPath, tr( "Text files (*.txt);;All files (*)" ) );
	if( file.isEmpty() ) { return; }

	m_logPath = file;
	m_logging = true;
	engine->profiler().setOutputFile( file );
	updateLogLabel();
}


void ProfilerDialog::stopLogging()
{
	if( auto* engine = Engine::audioEngine() )
	{
		engine->profiler().stopOutputFile();
	}
	m_logging = false;
	updateLogLabel();
}


void ProfilerDialog::updateLogLabel()
{
	m_logLabel->setText( m_logging
		? tr( "Logging to: %1" ).arg( m_logPath )
		: tr( "Not logging. The log stores the processing time of every audio period in microseconds." ) );
}

} // namespace lmms::gui

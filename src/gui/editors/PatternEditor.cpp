/*
 * PatternEditor.cpp - basic main-window for editing patterns
 *
 * Copyright (c) 2004-2008 Tobias Doerffel <tobydox/at/users.sourceforge.net>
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

#include "PatternEditor.h"

#include <QAction>
#include <QActionGroup>
#include <QCheckBox>
#include <QLabel>
#include <QMouseEvent>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QToolButton>
#include <QVBoxLayout>

#include "RandomInstrumentationDialog.h"
#include "AutomatableSlider.h"
#include "ClipView.h"
#include "SharedEditorSettings.h"
#include "ComboBox.h"
#include "ConfigManager.h"
#include "DataFile.h"
#include "GuiApplication.h"
#include "SongEditor.h"
#include "TrackContentWidget.h"
#include "embed.h"
#include "MainWindow.h"
#include "PatternStore.h"
#include "PatternTrack.h"
#include "Song.h"
#include "StringPairDrag.h"
#include "TextFloat.h"
#include "TimeLineWidget.h"
#include "TrackView.h"

#include "MidiClip.h"


namespace lmms::gui
{


PatternEditor::PatternEditor(PatternStore* ps) :
	TrackContainerView(ps),
	m_ps(ps),
	m_trackHeadWidth(ConfigManager::inst()->value("ui", "compacttrackbuttons").toInt() == 1
		? DEFAULT_SETTINGS_WIDGET_WIDTH_COMPACT + TRACK_OP_WIDTH_COMPACT
		: DEFAULT_SETTINGS_WIDGET_WIDTH + TRACK_OP_WIDTH),
	m_maxClipLength(TimePos::ticksPerBar()),
	m_zoomingModel(0, 0, 1024, nullptr, tr("Zoom"))
{
	setModel(ps);

	m_timeLine = new TimeLineWidget(m_trackHeadWidth, 32, pixelsPerBar(),
		Engine::getSong()->getTimeline(Song::PlayMode::Pattern),
		m_currentPosition, this
	);
	connect(m_timeLine->timeline(), &Timeline::positionChanged, this, &PatternEditor::updatePosition);
	// Pattern loops are usually much shorter than a bar; use a fine grid
	// rather than snapping manual loop markers to whole bars.
	m_timeLine->setSnapSize(1.0f / 16.0f);
	static_cast<QVBoxLayout*>(layout())->insertWidget(0, m_timeLine);

	connect(m_ps, &PatternStore::trackUpdated,
		this, &PatternEditor::updateMaxSteps);

	// Zoom: a manual value wins over fitting the pattern to the window.
	connect( &m_zoomingModel, &IntModel::dataChanged, this, [this]() {
		updatePixelsPerBar();
		if ( sharedEditorSettings()->isZoomLinked() )
		{
			sharedEditorSettings()->setPixelsPerBar( pixelsPerBar() );
		}
	} );
	connect( sharedEditorSettings(), &SharedEditorSettings::pixelsPerBarChanged, this, [this]() { syncZoomFromSharedSettings(); } );
	connect( sharedEditorSettings(), &SharedEditorSettings::zoomLinkedChanged, this, [this]( bool linked ) { if ( linked ) { syncZoomFromSharedSettings(); } } );
	if ( sharedEditorSettings()->isZoomLinked() ) { syncZoomFromSharedSettings(); }

	setFocusPolicy(Qt::StrongFocus);
	setFocus();
}




void PatternEditor::addSteps()
{
	makeSteps( false );
}

void PatternEditor::cloneSteps()
{
	makeSteps( true );
}




void PatternEditor::removeSteps()
{
	const TrackContainer::TrackList& tl = model()->tracks();

	for (const auto& track : tl)
	{
		if (track->type() == Track::Type::Instrument)
		{
			auto p = static_cast<MidiClip*>(track->getClip(m_ps->currentPattern()));
			p->removeSteps();
		}
	}
	updateMaxSteps();
}




void PatternEditor::addSampleTrack()
{
	(void) Track::create( Track::Type::Sample, model() );
}




void PatternEditor::addAutomationTrack()
{
	(void) Track::create( Track::Type::Automation, model() );
}




void PatternEditor::removeViewsForPattern(int pattern)
{
	for( TrackView* view : trackViews() )
	{
		view->getTrackContentWidget()->removeClipView(pattern);
	}
}



void PatternEditor::saveSettings(QDomDocument& doc, QDomElement& element)
{
	MainWindow::saveWidgetState( parentWidget(), element );
}

void PatternEditor::loadSettings(const QDomElement& element)
{
	MainWindow::restoreWidgetState(parentWidget(), element);
	updateMaxSteps();
}




void PatternEditor::dropEvent(QDropEvent* de)
{
	QString type = StringPairDrag::decodeKey( de );
	QString value = StringPairDrag::decodeValue( de );

	if( type.left( 6 ) == "track_" )
	{
		DataFile dataFile( value.toUtf8() );
		Track * t = Track::create( dataFile.content().firstChild().toElement(), model() );

		// Ensure pattern clips exist
		bool hasValidPatternClips = false;
		if (t->getClips().size() == static_cast<std::size_t>(m_ps->numOfPatterns()))
		{
			hasValidPatternClips = true;
			for (auto i = std::size_t{0}; i < t->getClips().size(); ++i)
			{
				if (t->getClips()[i]->startPosition() != TimePos(i, 0))
				{
					hasValidPatternClips = false;
					break;
				}
			}
		}
		if (!hasValidPatternClips)
		{
			t->deleteClips();
			t->createClipsForPattern(m_ps->numOfPatterns() - 1);
		}
		m_ps->updateAfterTrackAdd();

		de->accept();
	}
	else
	{
		TrackContainerView::dropEvent( de );
	}
	updateMaxSteps();
}


void PatternEditor::resizeEvent(QResizeEvent* re)
{
	updatePixelsPerBar();
}


void PatternEditor::updatePosition()
{
	//realignTracks();
	for (const auto& trackView : trackViews())
	{
		trackView->update();
	}
	emit positionChanged(m_currentPosition);
}

void PatternEditor::updatePixelsPerBar()
{
	const int fitPpb = m_maxClipLength != 0
		? (width() - m_trackHeadWidth) * TimePos::ticksPerBar() / m_maxClipLength
		: (width() - m_trackHeadWidth);

	setPixelsPerBar( m_zoomingModel.value() > 0
		? m_zoomingModel.value()
		: std::max( 16, fitPpb ) );
	m_timeLine->setPixelsPerBar(pixelsPerBar());
}




void PatternEditor::syncZoomFromSharedSettings()
{
	if ( !sharedEditorSettings()->isZoomLinked() ) { return; }

	const int ppb = sharedEditorSettings()->pixelsPerBar();
	if ( m_zoomingModel.value() != ppb )
	{
		const QSignalBlocker blocker( &m_zoomingModel );
		m_zoomingModel.setValue( ppb );
		updatePixelsPerBar();
	}
}

void PatternEditor::updateMaxSteps()
{
	const TrackContainer::TrackList& tl = model()->tracks();

	m_maxClipLength = 0;
	for (const auto& track : tl)
	{
		auto clip = track->getClip(m_ps->currentPattern());
		if (track->type() == Track::Type::Automation || track->type() == Track::Type::Sample)
		{
			// The length of automation and sample clips is updated to match the pattern length.
			clip->updateLength();
		}
		m_maxClipLength = std::max(m_maxClipLength, static_cast<tick_t>(clip->length()));
	}
	updatePixelsPerBar();
}


bool PatternEditor::allowRubberband() const
{
	return m_selectMode;
}




void PatternEditor::setSelectMode( bool selectMode )
{
	m_selectMode = selectMode;
	if ( !m_selectMode ) { stopRubberBand(); }
}




int PatternEditor::trackIndexFromSelectionPoint( int yPos ) const
{
	const TrackView* tv = trackViewAt( yPos - m_timeLine->height() );
	if ( tv ) { return trackViews().indexOf( const_cast<TrackView*>( tv ) ); }
	return yPos < m_timeLine->height() ? 0 : trackViews().count();
}




void PatternEditor::mousePressEvent( QMouseEvent* me )
{
	const QPoint pos = me->position().toPoint();
	if ( allowRubberband() )
	{
		m_rbScrollPos = QPoint( contentWidget()->horizontalScrollBar()->value(),
			contentWidget()->verticalScrollBar()->value() );
		m_rbOrigin = pos;
		m_rbPixelsPerBar = pixelsPerBar();

		rubberBand()->setEnabled( true );
		rubberBand()->setGeometry( QRect( m_rbOrigin, QSize() ) );
		rubberBand()->show();

		m_rbStartTrackview = trackIndexFromSelectionPoint( pos.y() );
		m_rbStartTimePos = TimePos( ( pos.x() - m_trackHeadWidth )
			/ pixelsPerBar() * TimePos::ticksPerBar() ) + m_currentPosition;
	}
	QWidget::mousePressEvent( me );
}




void PatternEditor::mouseMoveEvent( QMouseEvent* me )
{
	m_rbMousePos = me->position().toPoint();
	updateRubberband();
	QWidget::mouseMoveEvent( me );
}




void PatternEditor::mouseReleaseEvent( QMouseEvent* me )
{
	stopRubberBand();
	QWidget::mouseReleaseEvent( me );
}




void PatternEditor::updateRubberband()
{
	if ( !rubberBandActive() ) { return; }

	int originX = m_rbOrigin.x();
	if ( m_rbPixelsPerBar != pixelsPerBar() && m_rbPixelsPerBar > 0 )
	{
		originX = m_trackHeadWidth + ( originX - m_trackHeadWidth ) * pixelsPerBar() / m_rbPixelsPerBar;
	}

	const int hs = ( contentWidget()->horizontalScrollBar()->value() - m_rbScrollPos.x() )
		* pixelsPerBar() / TimePos::ticksPerBar();
	const int vs = contentWidget()->verticalScrollBar()->value() - m_rbScrollPos.y();

	const QPoint origin( qMax( originX - hs, m_trackHeadWidth ), m_rbOrigin.y() - vs );

	rubberBand()->setGeometry( QRect( origin,
		contentWidget()->mapFromParent( QPoint( m_rbMousePos.x(), m_rbMousePos.y() ) ) ).normalized() );

	const int rbTrackView = trackIndexFromSelectionPoint( m_rbMousePos.y() );
	const TimePos rbTimePos = TimePos( ( qMin( m_rbMousePos.x(), width() ) - m_trackHeadWidth )
		/ pixelsPerBar() * TimePos::ticksPerBar() ) + m_currentPosition;

	for ( auto& it : findChildren<selectableObject*>() )
	{
		auto clip = dynamic_cast<ClipView*>( it );
		if ( !clip ) { continue; }
		const auto indexOfTrackView = trackViews().indexOf( clip->getTrackView() );
		const bool betweenViews = indexOfTrackView >= qMin( m_rbStartTrackview, rbTrackView )
			&& indexOfTrackView <= qMax( m_rbStartTrackview, rbTrackView );
		const bool betweenTime = clip->getClip()->endPosition() >= qMin( m_rbStartTimePos, rbTimePos )
			&& clip->getClip()->startPosition() <= qMax( m_rbStartTimePos, rbTimePos );
		it->setSelected( betweenViews && betweenTime );
	}
}




void PatternEditor::makeSteps( bool clone )
{
	const TrackContainer::TrackList& tl = model()->tracks();

	for (const auto& track : tl)
	{
		if (track->type() == Track::Type::Instrument)
		{
			auto p = static_cast<MidiClip*>(track->getClip(m_ps->currentPattern()));
			if( clone )
			{
				p->cloneSteps();
			} else
			{
				p->addSteps();
			}
		}
	}
	updateMaxSteps();
}

// Creates a clone of the current pattern track with the same content, but no clips in the song editor
// TODO: Avoid repeated code from cloneTrack and clearTrack in TrackOperationsWidget somehow
void PatternEditor::cloneClip()
{
	// Get the current PatternTrack id
	auto ps = static_cast<PatternStore*>(model());
	const int currentPattern = ps->currentPattern();

	PatternTrack* pt = PatternTrack::findPatternTrack(currentPattern);

	if (pt)
	{
		// Clone the track
		Track* newTrack = pt->clone();
		ps->setCurrentPattern(static_cast<PatternTrack*>(newTrack)->patternIndex());

		// Track still have the clips which is undesirable in this case, clear the track
		newTrack->lock();
		newTrack->deleteClips();
		newTrack->unlock();
	}
}




PatternEditorWindow::PatternEditorWindow(PatternStore* ps) :
	Editor(false),
	m_editor(new PatternEditor(ps))
{
	setWindowIcon(embed::getIconPixmap("pattern_track_btn"));
	setWindowTitle(tr("Pattern Editor"));
	setCentralWidget(m_editor);

	setAcceptDrops(true);
	m_toolBar->setAcceptDrops(true);
	connect(m_toolBar, SIGNAL(dragEntered(QDragEnterEvent*)), m_editor, SLOT(dragEnterEvent(QDragEnterEvent*)));
	connect(m_toolBar, SIGNAL(dropped(QDropEvent*)), m_editor, SLOT(dropEvent(QDropEvent*)));

	// TODO: Use style sheet
	if (ConfigManager::inst()->value("ui", "compacttrackbuttons").toInt())
	{
		setMinimumWidth(TRACK_OP_WIDTH_COMPACT + DEFAULT_SETTINGS_WIDGET_WIDTH_COMPACT + 2 * ClipView::BORDER_WIDTH + 384);
	}
	else
	{
		setMinimumWidth(TRACK_OP_WIDTH + DEFAULT_SETTINGS_WIDGET_WIDTH + 2 * ClipView::BORDER_WIDTH + 384);
	}

	m_playAction->setToolTip(tr("Play/pause current pattern (Space)"));
	m_stopAction->setToolTip(tr("Stop playback of current pattern (Space)"));


	// Pattern selector
	DropToolBar* patternSelectionToolBar = addDropToolBarToTop(tr("Pattern selector"));

	m_patternComboBox = new ComboBox(m_toolBar);
	m_patternComboBox->setFixedSize(200, ComboBox::DEFAULT_HEIGHT);
	m_patternComboBox->setModel(&ps->m_patternComboBoxModel);

	patternSelectionToolBar->addWidget(m_patternComboBox);


	// Track actions
	DropToolBar *trackAndStepActionsToolBar = addDropToolBarToTop(tr("Track and step actions"));


	trackAndStepActionsToolBar->addAction(embed::getIconPixmap("add_pattern_track"), tr("New pattern"),
						Engine::getSong(), SLOT(addPatternTrack()));
	trackAndStepActionsToolBar->addAction(embed::getIconPixmap("clone_pattern_track_clip"), tr("Clone pattern"),
						m_editor, SLOT(cloneClip()));
	trackAndStepActionsToolBar->addAction(embed::getIconPixmap("add_sample_track"),	tr("Add sample-track"),
						m_editor, SLOT(addSampleTrack()));
	trackAndStepActionsToolBar->addAction(embed::getIconPixmap("add_automation"), tr("Add automation-track"),
						m_editor, SLOT(addAutomationTrack()));
	auto recordAutomationAction = trackAndStepActionsToolBar->addAction(
		embed::getIconPixmap("record"), tr("Record automation into pattern (automatically records moved knobs/sliders)"));
	recordAutomationAction->setCheckable(true);
	recordAutomationAction->setChecked(ps->isRecordingAutomation());
	connect(recordAutomationAction, &QAction::toggled, [ps](bool checked) {
		ps->setRecordingAutomation(checked);
	});

	auto recordMenu = new QMenu(m_toolBar);
	auto touchAction = recordMenu->addAction(tr("Touch mode (Auto-disarm after 4s idle)"));
	touchAction->setCheckable(true);
	touchAction->setChecked(ps->recordMode() == PatternStore::RecordMode::Touch);
	auto writeAction = recordMenu->addAction(tr("Write mode (Continuous recording)"));
	writeAction->setCheckable(true);
	writeAction->setChecked(ps->recordMode() == PatternStore::RecordMode::Write);
	auto modeGroup = new QActionGroup(recordMenu);
	modeGroup->addAction(touchAction);
	modeGroup->addAction(writeAction);
	connect(touchAction, &QAction::triggered, [ps]() {
		ps->setRecordMode(PatternStore::RecordMode::Touch);
	});
	connect(writeAction, &QAction::triggered, [ps]() {
		ps->setRecordMode(PatternStore::RecordMode::Write);
	});
	recordAutomationAction->setMenu(recordMenu);

	connect(ps, &PatternStore::recordingAutomationChanged, recordAutomationAction, [recordAutomationAction](bool rec) {
		if (recordAutomationAction->isChecked() != rec)
		{
			recordAutomationAction->setChecked(rec);
		}
	});

	auto cleanAutoAction = trackAndStepActionsToolBar->addAction(
		embed::getIconPixmap("edit_delete"), tr("Remove unused automation tracks"));
	connect(cleanAutoAction, &QAction::triggered, [ps]() {
		int count = ps->removeUnusedAutomationTracks();
		TextFloat::displayMessage(tr("Cleaned Automation"), tr("Removed %1 unused automation track(s) from Pattern Editor.").arg(count), embed::getIconPixmap("edit_delete"), 2500);
	});

	auto exportPatternAction = trackAndStepActionsToolBar->addAction(
		embed::getIconPixmap("project_export"), tr("Export pattern to audio file..."));
	connect(exportPatternAction, &QAction::triggered, []() {
		if (getGUI() && getGUI()->mainWindow())
		{
			getGUI()->mainWindow()->exportPattern();
		}
	});

	auto patternLenAction = trackAndStepActionsToolBar->addAction(
		embed::getIconPixmap("max_length"), tr("Pattern length limit..."));
	patternLenAction->setToolTip(tr("Set the maximum pattern length (LCM of clip lengths). Applies to both Pattern and Song Editor."));
	connect(patternLenAction, &QAction::triggered, [this]() {
		QDialog lengthDialog(this);
		lengthDialog.setWindowTitle(tr("Pattern length limit"));
		lengthDialog.setModal(true);

		auto* dialogLayout = new QVBoxLayout(&lengthDialog);

		const double currentCap = ConfigManager::inst()->patternLengthCap();
		const bool isUnlimited = currentCap <= 0.0;

		auto* unlimitedCheck = new QCheckBox(tr("Unlimited"), &lengthDialog);
		unlimitedCheck->setChecked(isUnlimited);
		unlimitedCheck->setToolTip(tr("No user-defined cap (bounded internally for safety)"));

		auto* barsSpin = new QDoubleSpinBox(&lengthDialog);
		barsSpin->setRange(0.1, 1000000.0);
		barsSpin->setDecimals(2);
		barsSpin->setSingleStep(0.5);
		barsSpin->setValue(isUnlimited ? 32.0 : currentCap);
		barsSpin->setSuffix(tr(" bars"));
		barsSpin->setEnabled(!isUnlimited);
		connect(unlimitedCheck, &QCheckBox::toggled, barsSpin, &QDoubleSpinBox::setEnabled);

		dialogLayout->addWidget(unlimitedCheck);
		dialogLayout->addWidget(barsSpin);

		auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &lengthDialog);
		dialogLayout->addWidget(buttons);
		connect(buttons, &QDialogButtonBox::accepted, &lengthDialog, &QDialog::accept);
		connect(buttons, &QDialogButtonBox::rejected, &lengthDialog, &QDialog::reject);

		if (lengthDialog.exec() == QDialog::Accepted)
		{
			const double newCap = unlimitedCheck->isChecked() ? 0.0 : barsSpin->value();
			ConfigManager::inst()->setPatternLengthCap(newCap);
			// Persist the cap inside the project file as well, so each
			// project remembers the limit it was saved with.
			Engine::patternStore()->setLengthCapOverride(newCap);
			m_editor->updateMaxSteps();

			// Pattern clip views in the Song Editor cache their rendered
			// pattern strip, so force a repaint of all clip views there too.
			if (auto* se = getGUI() ? getGUI()->songEditor() : nullptr)
			{
				for (auto* tv : se->m_editor->trackViews())
				{
					if (auto* tcw = tv->getTrackContentWidget())
					{
						tcw->update();
					}
				}
			}
		}
	});

	trackAndStepActionsToolBar->addSeparator();

	auto genRandomBtn = new QToolButton(trackAndStepActionsToolBar);
	genRandomBtn->setText(tr("Random Synths..."));
	genRandomBtn->setIcon(embed::getIconPixmap("arp_random"));
	genRandomBtn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
	genRandomBtn->setToolTip(tr("Generate randomized synth instrument tracks with specified instrument & effect count into Pattern Editor"));
	connect(genRandomBtn, &QToolButton::clicked, [this, ps]() {
		RandomInstrumentationDialog dlg(this);
		if (dlg.exec() == QDialog::Accepted)
		{
			generateRandomInstrumentation(ps, dlg.instrumentCount(), dlg.effectCount(), dlg.polyphonyCount());
		}
	});
	trackAndStepActionsToolBar->addWidget(genRandomBtn);

	auto randomizeAllBtn = new QToolButton(trackAndStepActionsToolBar);
	randomizeAllBtn->setText(tr("Randomize All"));
	randomizeAllBtn->setIcon(embed::getIconPixmap("random_wave_active"));
	randomizeAllBtn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
	randomizeAllBtn->setToolTip(tr("Randomize knobs, sliders, and synth parameters across all instruments"));
	connect(randomizeAllBtn, &QToolButton::clicked, [this]() {
		auto randomizeTrackList = [](const TrackContainer::TrackList& tl) {
			for (Track* t : tl)
			{
				auto it = dynamic_cast<InstrumentTrack*>(t);
				if (!it) { continue; }
				it->randomizeParameters(false);
			}
		};

		randomizeTrackList(Engine::getSong()->tracks());
		randomizeTrackList(Engine::patternStore()->tracks());

		TextFloat::displayMessage(
			tr("Instruments Randomized"),
			tr("Randomized knobs, sliders, and synth parameters across all instruments!"),
			embed::getIconPixmap("random_wave_active"),
			2500
		);
	});
	trackAndStepActionsToolBar->addWidget(randomizeAllBtn);

	auto stretch = new QWidget(m_toolBar);
	stretch->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
	trackAndStepActionsToolBar->addWidget(stretch);


	// Step actions
	trackAndStepActionsToolBar->addAction(embed::getIconPixmap("step_btn_remove"), tr("Remove steps"),
						m_editor, SLOT(removeSteps()));
	trackAndStepActionsToolBar->addAction(embed::getIconPixmap("step_btn_add"), tr("Add steps"),
						m_editor, SLOT(addSteps()));
	trackAndStepActionsToolBar->addAction( embed::getIconPixmap("step_btn_duplicate"), tr("Clone Steps"),
						m_editor, SLOT(cloneSteps()));

	trackAndStepActionsToolBar->addSeparator();
	auto selectModeAction = trackAndStepActionsToolBar->addAction(
		embed::getIconPixmap("edit_select"), tr("Select mode (rubber band selection)"));
	selectModeAction->setCheckable(true);
	selectModeAction->setChecked(m_editor->allowRubberband());
	connect(selectModeAction, &QAction::toggled, m_editor, &PatternEditor::setSelectMode);

	// Zoom controls
	auto* zoomToolBar = addDropToolBarToTop( tr( "Zoom controls" ) );

	auto* zoomLabel = new QLabel( m_toolBar );
	zoomLabel->setPixmap( embed::getIconPixmap( "zoom" ) );

	auto* zoomSlider = new AutomatableSlider( m_toolBar, tr( "Zoom" ) );
	zoomSlider->setModel( &m_editor->zoomingModel() );
	zoomSlider->setOrientation( Qt::Horizontal );
	zoomSlider->setPageStep( 32 );
	zoomSlider->setFocusPolicy( Qt::NoFocus );
	zoomSlider->setFixedSize( 100, 26 );
	zoomSlider->setToolTip( tr( "Zoom in pixels per bar (0 = fit the pattern to the width)" ) );

	zoomToolBar->addWidget( zoomLabel );
	zoomToolBar->addWidget( zoomSlider );

	auto* fitAction = zoomToolBar->addAction( tr( "Fit" ) );
	connect( fitAction, &QAction::triggered, [this]() { m_editor->zoomingModel().setValue( 0 ); } );

	auto* linkZoomAction = zoomToolBar->addAction( tr( "Link zoom" ) );
	linkZoomAction->setCheckable( true );
	linkZoomAction->setChecked( sharedEditorSettings()->isZoomLinked() );
	linkZoomAction->setToolTip( tr( "Use the same horizontal zoom as the Song Editor and Piano Roll.\nUncheck to zoom this window separately." ) );
	connect( linkZoomAction, &QAction::toggled, sharedEditorSettings(), &SharedEditorSettings::setZoomLinked );
	connect( sharedEditorSettings(), &SharedEditorSettings::zoomLinkedChanged, linkZoomAction, &QAction::setChecked );

	connect(&ps->m_patternComboBoxModel, SIGNAL(dataChanged()),
			m_editor, SLOT(updatePosition()));
	connect(&ps->m_patternComboBoxModel, &ComboBoxModel::dataChanged, m_editor, &PatternEditor::updateMaxSteps);

	auto viewNext = new QAction(this);
	connect(viewNext, SIGNAL(triggered()), m_patternComboBox, SLOT(selectNext()));
	viewNext->setShortcut(Qt::Key_Plus);
	addAction(viewNext);

	auto viewPrevious = new QAction(this);
	connect(viewPrevious, SIGNAL(triggered()), m_patternComboBox, SLOT(selectPrevious()));
	viewPrevious->setShortcut(Qt::Key_Minus);
	addAction(viewPrevious);
}


QSize PatternEditorWindow::sizeHint() const
{
	return {minimumWidth() + 10, 300};
}


void PatternEditorWindow::play()
{
	if (Engine::getSong()->playMode() != Song::PlayMode::Pattern)
	{
		Engine::getSong()->playPattern();
	}
	else
	{
		Engine::getSong()->togglePause();
	}
}


void PatternEditorWindow::stop()
{
	Engine::getSong()->stop();
}


} // namespace lmms::gui

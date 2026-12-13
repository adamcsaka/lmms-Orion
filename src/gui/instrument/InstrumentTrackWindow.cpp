/*
 * InstrumentTrackWindow.cpp - implementation of InstrumentTrackWindow class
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

#include "InstrumentTrackWindow.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QDoubleSpinBox>
#include <QDropEvent>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QPushButton>
#include <QTableWidget>
#include <QVBoxLayout>

#include "AutomatableButton.h"
#include "ComboBox.h"
#include "ConfigManager.h"
#include "DataFile.h"
#include "EffectRackView.h"
#include "Engine.h"
#include "FileBrowser.h"
#include "FileDialog.h"
#include "GroupBox.h"
#include "GuiApplication.h"
#include "Instrument.h"
#include "InstrumentFunctionViews.h"
#include "InstrumentFunctions.h"
#include "InstrumentMidiIOView.h"
#include "InstrumentSoundShapingView.h"
#include "InstrumentTrack.h"
#include "InstrumentTrackView.h"
#include "InstrumentTuningView.h"
#include "Knob.h"
#include "LcdFloatSpinBox.h"
#include "LcdSpinBox.h"
#include "LedCheckBox.h"
#include "LeftRightNav.h"
#include "MainWindow.h"
#include "MixerChannelLcdSpinBox.h"
#include "PianoView.h"
#include "PluginFactory.h"
#include "PluginView.h"
#include "ProjectJournal.h"
#include "Song.h"
#include "StringPairDrag.h"
#include "SubWindow.h"
#include "TabWidget.h"
#include "TextFloat.h"
#include "TrackContainerView.h"
#include "TrackLabelButton.h"
#include "embed.h"

namespace lmms::gui {

const int INSTRUMENT_WIDTH = 254;
const int INSTRUMENT_HEIGHT = INSTRUMENT_WIDTH;
const int PIANO_HEIGHT = 80;

//! Editor for the per-track velocity mappings. Any automatable control of the
//! track or its instrument can be bound to the played velocity with its own
//! minimum/maximum range, like a keyboard-shortcut step list.
class VelocityMappingDialog : public QDialog
{
public:
	VelocityMappingDialog( InstrumentTrack* track, QWidget* parent ) :
		QDialog( parent ),
		m_track( track )
	{
		setWindowTitle( tr( "Velocity mappings" ) );
		resize( 760, 340 );

		auto* layout = new QVBoxLayout( this );
		auto* hint = new QLabel( tr( "Bind any instrument control to the velocity of the played note. "
			"The control is set to Min at velocity 0 and to Max at velocity 127 (Invert swaps them)." ), this );
		hint->setWordWrap( true );
		layout->addWidget( hint );

		QList<AutomatableModel*> models = track->findChildren<AutomatableModel*>();
		if( track->instrument() )
		{
			models.append( track->instrument()->findChildren<AutomatableModel*>() );
		}
		for( auto* model : models )
		{
			if( model && !model->displayName().isEmpty() )
			{
				m_models.append( model );
			}
		}

		m_table = new QTableWidget( 0, 6, this );
		m_table->setHorizontalHeaderLabels( { tr( "Target" ), tr( "Min" ), tr( "Max" ),
			tr( "Invert" ), tr( "On" ), QString() } );
		m_table->horizontalHeader()->setSectionResizeMode( 0, QHeaderView::Stretch );
		m_table->horizontalHeader()->setStretchLastSection( true );
		m_table->verticalHeader()->hide();
		layout->addWidget( m_table, 1 );

		for( const auto& mapping : track->velocityMappings() )
		{
			addRow( mapping );
		}
		if( m_table->rowCount() == 0 )
		{
			addRow( {} );
		}

		auto* addButton = new QPushButton( tr( "Add mapping" ), this );
		connect( addButton, &QPushButton::clicked, this, [this] { addRow( {} ); } );
		layout->addWidget( addButton );

		auto* buttons = new QDialogButtonBox( QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this );
		connect( buttons, &QDialogButtonBox::accepted, this, &QDialog::accept );
		connect( buttons, &QDialogButtonBox::rejected, this, &QDialog::reject );
		layout->addWidget( buttons );
	}

	void accept() override
	{
		auto& mappings = m_track->velocityMappings();
		mappings.clear();
		for( int row = 0; row < m_table->rowCount(); ++row )
		{
			auto* target = qobject_cast<QComboBox*>( m_table->cellWidget( row, 0 ) );
			auto* minSpin = qobject_cast<QDoubleSpinBox*>( m_table->cellWidget( row, 1 ) );
			auto* maxSpin = qobject_cast<QDoubleSpinBox*>( m_table->cellWidget( row, 2 ) );
			auto* invert = qobject_cast<QCheckBox*>( m_table->cellWidget( row, 3 ) );
			auto* enabled = qobject_cast<QCheckBox*>( m_table->cellWidget( row, 4 ) );
			if( !target || !minSpin || !maxSpin || target->currentData().toUInt() == 0 )
			{
				continue;
			}

			InstrumentTrack::VelocityMapping mapping;
			mapping.targetId = target->currentData().toUInt();
			mapping.minValue = static_cast<float>( minSpin->value() );
			mapping.maxValue = static_cast<float>( maxSpin->value() );
			mapping.invert = invert && invert->isChecked();
			mapping.enabled = !enabled || enabled->isChecked();
			mappings.push_back( mapping );
		}
		QDialog::accept();
	}

private:
	jo_id_t resolvedId( const InstrumentTrack::VelocityMapping& mapping ) const
	{
		if( !mapping.targetIsSavedId )
		{
			return mapping.targetId;
		}
		auto* journal = Engine::projectJournal();
		if( journal == nullptr )
		{
			return mapping.targetId;
		}
		for( const auto id : { mapping.targetId,
			ProjectJournal::idFromSave( mapping.targetId ),
			ProjectJournal::idToSave( mapping.targetId ) } )
		{
			if( auto* object = journal->journallingObject( id ) )
			{
				if( dynamic_cast<AutomatableModel*>( object ) )
				{
					return id;
				}
			}
		}
		return mapping.targetId;
	}

	void addRow( const InstrumentTrack::VelocityMapping& mapping )
	{
		const int row = m_table->rowCount();
		m_table->insertRow( row );

		auto* target = new QComboBox( m_table );
		const jo_id_t wantedId = resolvedId( mapping );
		for( auto* model : m_models )
		{
			target->addItem( QString( "%1  [%2]" ).arg( model->displayName(), model->objectName() ),
				QVariant::fromValue<uint>( model->id() ) );
			if( model->id() == wantedId )
			{
				target->setCurrentIndex( target->count() - 1 );
			}
		}
		m_table->setCellWidget( row, 0, target );

		auto* minSpin = new QDoubleSpinBox( m_table );
		minSpin->setRange( -1000000.0, 1000000.0 );
		minSpin->setDecimals( 4 );
		minSpin->setValue( mapping.minValue );
		m_table->setCellWidget( row, 1, minSpin );

		auto* maxSpin = new QDoubleSpinBox( m_table );
		maxSpin->setRange( -1000000.0, 1000000.0 );
		maxSpin->setDecimals( 4 );
		maxSpin->setValue( mapping.maxValue );
		m_table->setCellWidget( row, 2, maxSpin );

		auto* invert = new QCheckBox( m_table );
		invert->setChecked( mapping.invert );
		m_table->setCellWidget( row, 3, invert );

		auto* enabled = new QCheckBox( m_table );
		enabled->setChecked( mapping.enabled );
		m_table->setCellWidget( row, 4, enabled );

		auto* remove = new QPushButton( tr( "Remove" ), m_table );
		connect( remove, &QPushButton::clicked, this, [this, remove] {
			for( int r = 0; r < m_table->rowCount(); ++r )
			{
				if( m_table->cellWidget( r, 5 ) == remove )
				{
					m_table->removeRow( r );
					break;
				}
			}
		} );
		m_table->setCellWidget( row, 5, remove );
	}

	InstrumentTrack* m_track;
	QList<AutomatableModel*> m_models;
	QTableWidget* m_table;
};

InstrumentTrackWindow::InstrumentTrackWindow(InstrumentTrackView* _itv)
	: QWidget()
	, ModelView(_itv ? _itv->model() : nullptr, this)
	, m_track(_itv ? _itv->model() : nullptr)
	, m_itv(_itv)
	, m_instrumentView(nullptr)
{
	setAcceptDrops(true);

	// init own layout + widgets
	setFocusPolicy(Qt::StrongFocus);
	auto vlayout = new QVBoxLayout(this);
	vlayout->setContentsMargins(0, 0, 0, 0);
	vlayout->setSpacing(0);

	auto generalSettingsWidget = new QWidget(this);
	auto generalSettingsLayout = new QVBoxLayout(generalSettingsWidget);

	auto nameAndChangeTrackWidget = new QWidget(generalSettingsWidget);
	auto nameAndChangeTrackLayout = new QHBoxLayout(nameAndChangeTrackWidget);
	nameAndChangeTrackLayout->setContentsMargins(0, 0, 0, 0);
	nameAndChangeTrackLayout->setSpacing(2);

	// setup line edit for changing instrument track name
	m_nameLineEdit = new QLineEdit;
	connect(m_nameLineEdit, SIGNAL(textChanged(const QString&)), this, SLOT(textChanged(const QString&)));

	m_nameLineEdit->setSizePolicy(QSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed));
	nameAndChangeTrackLayout->addWidget(m_nameLineEdit, 1);

	// set up left/right arrows for changing instrument
	m_leftRightNav = new LeftRightNav(this);
	connect(m_leftRightNav, SIGNAL(onNavLeft()), this, SLOT(viewPrevInstrument()));
	connect(m_leftRightNav, SIGNAL(onNavRight()), this, SLOT(viewNextInstrument()));
	// m_leftRightNav->setShortcuts();
	nameAndChangeTrackLayout->addWidget(m_leftRightNav);

	auto randBtn = new QPushButton(nameAndChangeTrackWidget);
	randBtn->setIcon(embed::getIconPixmap("random_wave_active", 16, 16));
	randBtn->setToolTip(tr("Randomize this instrument's parameters"));
	randBtn->setFixedSize(22, 22);
	connect(randBtn, &QPushButton::clicked, this, [this]() {
		if (m_track)
		{
			m_track->randomizeParameters();
			TextFloat::displayMessage(tr("Instrument Randomized"),
				tr("Randomized parameters for %1!").arg(m_track->name()), embed::getIconPixmap("random_wave_active"),
				2500);
		}
	});
	nameAndChangeTrackLayout->addWidget(randBtn);

	nameAndChangeTrackWidget->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
	generalSettingsLayout->addWidget(nameAndChangeTrackWidget);

	auto basicControlsLayout = new QGridLayout;
	basicControlsLayout->setHorizontalSpacing(3);
	basicControlsLayout->setVerticalSpacing(0);
	basicControlsLayout->setContentsMargins(0, 0, 0, 0);

	QString labelStyleSheet = "font-size: 10px;";
	Qt::Alignment labelAlignment = Qt::AlignHCenter | Qt::AlignTop;
	Qt::Alignment widgetAlignment = Qt::AlignHCenter | Qt::AlignCenter;

	auto soloMuteLayout = new QVBoxLayout();
	soloMuteLayout->setContentsMargins(0, 0, 2, 0);
	soloMuteLayout->setSpacing(2);

	m_muteBtn = new AutomatableButton(this, tr("Mute"));
	m_muteBtn->setModel(m_track ? &m_track->m_mutedModel : nullptr);
	m_muteBtn->setCheckable(true);
	m_muteBtn->setObjectName("btn-mute");
	m_muteBtn->setToolTip(tr("Mute this instrument"));
	soloMuteLayout->addWidget(m_muteBtn, 0, widgetAlignment);

	m_soloBtn = new AutomatableButton(this, tr("Solo"));
	m_soloBtn->setModel(m_track ? &m_track->m_soloModel : nullptr);
	m_soloBtn->setCheckable(true);
	m_soloBtn->setObjectName("btn-solo");
	m_soloBtn->setToolTip(tr("Solo this instrument"));
	soloMuteLayout->addWidget(m_soloBtn, 0, widgetAlignment);

	basicControlsLayout->addLayout(soloMuteLayout, 0, 0, 2, 1, widgetAlignment);

	// set up volume knob
	m_volumeKnob = new VolumeKnob(KnobType::Bright26, nullptr, tr("Volume"));
	m_volumeKnob->setHintText(tr("Volume:"), "%");

	basicControlsLayout->addWidget(m_volumeKnob, 0, 1);
	basicControlsLayout->setAlignment(m_volumeKnob, widgetAlignment);

	auto label = new QLabel(tr("VOL"), this);
	label->setStyleSheet(labelStyleSheet);
	basicControlsLayout->addWidget(label, 1, 1);
	basicControlsLayout->setAlignment(label, labelAlignment);

	// set up panning knob
	m_panningKnob = new Knob(KnobType::Bright26, nullptr, tr("Panning"));
	m_panningKnob->setHintText(tr("Panning:"), "");

	basicControlsLayout->addWidget(m_panningKnob, 0, 2);
	basicControlsLayout->setAlignment(m_panningKnob, widgetAlignment);

	label = new QLabel(tr("PAN"), this);
	label->setStyleSheet(labelStyleSheet);
	basicControlsLayout->addWidget(label, 1, 2);
	basicControlsLayout->setAlignment(label, labelAlignment);

	basicControlsLayout->setColumnStretch(3, 1);

	// set up pitch knob
	m_pitchKnob = new Knob(KnobType::Bright26, nullptr, tr("Pitch"));
	m_pitchKnob->setHintText(tr("Pitch:"), " " + tr("cents"));

	basicControlsLayout->addWidget(m_pitchKnob, 0, 4);
	basicControlsLayout->setAlignment(m_pitchKnob, widgetAlignment);

	m_pitchLabel = new QLabel(tr("PITCH"), this);
	m_pitchLabel->setStyleSheet(labelStyleSheet);
	basicControlsLayout->addWidget(m_pitchLabel, 1, 4);
	basicControlsLayout->setAlignment(m_pitchLabel, labelAlignment);

	// set up pitch range knob
	m_pitchRangeSpinBox = new LcdSpinBox(2, nullptr, tr("Pitch range (semitones)"));

	basicControlsLayout->addWidget(m_pitchRangeSpinBox, 0, 5);
	basicControlsLayout->setAlignment(m_pitchRangeSpinBox, widgetAlignment);

	m_pitchRangeLabel = new QLabel(tr("RANGE"), this);
	m_pitchRangeLabel->setStyleSheet(labelStyleSheet);
	basicControlsLayout->addWidget(m_pitchRangeLabel, 1, 5);
	basicControlsLayout->setAlignment(m_pitchRangeLabel, labelAlignment);

	basicControlsLayout->setColumnStretch(6, 1);

	// setup spinbox for selecting Mixer-channel
	m_mixerChannelNumber = new MixerChannelLcdSpinBox(2, nullptr, tr("Mixer channel"), m_itv);

	basicControlsLayout->addWidget(m_mixerChannelNumber, 0, 7);
	basicControlsLayout->setAlignment(m_mixerChannelNumber, widgetAlignment);

	label = new QLabel(tr("CHAN"), this);
	label->setStyleSheet(labelStyleSheet);
	basicControlsLayout->addWidget(label, 1, 7);
	basicControlsLayout->setAlignment(label, labelAlignment);

	// setup spinbox for MIDI Group (Layering & Cross-routing)
	m_midiGroupNumber = new LcdSpinBox(2, nullptr, tr("MIDI Group (Cross-Track Layering & Routing)"));
	m_midiGroupNumber->addTextForValue(0, "--");
	basicControlsLayout->addWidget(m_midiGroupNumber, 0, 8);
	basicControlsLayout->setAlignment(m_midiGroupNumber, widgetAlignment);

	m_midiGroupLabel = new QLabel(tr("GRP"), this);
	m_midiGroupLabel->setStyleSheet(labelStyleSheet);
	basicControlsLayout->addWidget(m_midiGroupLabel, 1, 8);
	basicControlsLayout->setAlignment(m_midiGroupLabel, labelAlignment);

	// setup spinbox for Max Polyphony (Voice limit to protect CPU)
	m_maxPolyphonyNumber = new LcdSpinBox(2, nullptr, tr("Max Polyphony (Voice limit to protect CPU, 00 = unlimited)"));
	m_maxPolyphonyNumber->addTextForValue(0, "oo");
	basicControlsLayout->addWidget(m_maxPolyphonyNumber, 0, 9);
	basicControlsLayout->setAlignment(m_maxPolyphonyNumber, widgetAlignment);

	m_maxPolyphonyLabel = new QLabel(tr("POLY"), this);
	m_maxPolyphonyLabel->setStyleSheet(labelStyleSheet);
	basicControlsLayout->addWidget(m_maxPolyphonyLabel, 1, 9);
	basicControlsLayout->setAlignment(m_maxPolyphonyLabel, labelAlignment);

	auto saveSettingsBtn = new QPushButton(embed::getIconPixmap("project_save"), QString());
	saveSettingsBtn->setMinimumSize(32, 32);

	connect(saveSettingsBtn, SIGNAL(clicked()), this, SLOT(saveSettingsBtnClicked()));

	saveSettingsBtn->setToolTip(tr("Save current instrument track settings in a preset file"));

	basicControlsLayout->addWidget(saveSettingsBtn, 0, 10);

	label = new QLabel(tr("SAVE"), this);
	label->setStyleSheet(labelStyleSheet);
	basicControlsLayout->addWidget(label, 1, 10);
	basicControlsLayout->setAlignment(label, labelAlignment);

	// Per-track swing override: -1 = inherit song swing, 0-100 = percent.
	// Scroll wheel / drag / double-click all adjust by 0.1 steps.
	m_swingSpinBox = new LcdFloatSpinBox(3, 1, tr("Track swing (-1 = song swing)"), this);
	m_swingSpinBox->setToolTip(tr("Track swing: -1 inherits the song swing, 0-100 sets a per-track percentage. Scroll or drag to adjust in 0.1 steps."));
	basicControlsLayout->addWidget(m_swingSpinBox, 0, 11);
	basicControlsLayout->setAlignment(m_swingSpinBox, widgetAlignment);

	label = new QLabel(tr("SWING"), this);
	label->setStyleSheet(labelStyleSheet);
	basicControlsLayout->addWidget(label, 1, 11);
	basicControlsLayout->setAlignment(label, labelAlignment);

	// Velocity shaping, directly under the swing control:
	// sensitivity (-100..100, 0 = the piano-roll velocity has no effect,
	// negative = inverted) and a random variation in percent.
	m_velocitySensitivitySpinBox = new LcdFloatSpinBox(4, 0, tr("Velocity sensitivity (-100 = inverted, 0 = off)"), this);
	m_velocitySensitivitySpinBox->setToolTip(tr("Velocity sensitivity: 100 = normal, 0 = the piano roll velocity is ignored, -100 = inverted. Values in between blend toward the neutral velocity."));
	basicControlsLayout->addWidget(m_velocitySensitivitySpinBox, 2, 11);
	basicControlsLayout->setAlignment(m_velocitySensitivitySpinBox, widgetAlignment);

	label = new QLabel(tr("VEL"), this);
	label->setStyleSheet(labelStyleSheet);
	basicControlsLayout->addWidget(label, 3, 11);
	basicControlsLayout->setAlignment(label, labelAlignment);

	m_velocityRandomSpinBox = new LcdFloatSpinBox(3, 0, tr("Velocity randomization (%)"), this);
	m_velocityRandomSpinBox->setToolTip(tr("Randomizes each note's velocity by +/- this percentage. 0 turns it off."));
	basicControlsLayout->addWidget(m_velocityRandomSpinBox, 2, 10);
	basicControlsLayout->setAlignment(m_velocityRandomSpinBox, widgetAlignment);

	label = new QLabel(tr("VRND"), this);
	label->setStyleSheet(labelStyleSheet);
	basicControlsLayout->addWidget(label, 3, 10);
	basicControlsLayout->setAlignment(label, labelAlignment);

	auto velocityMapButton = new QPushButton(tr("VMAP"), this);
	velocityMapButton->setToolTip(tr("Bind any instrument control to note velocity with its own minimum and maximum"));
	basicControlsLayout->addWidget(velocityMapButton, 0, 12);
	basicControlsLayout->setAlignment(velocityMapButton, widgetAlignment);

	label = new QLabel(tr("VEL MAP"), this);
	label->setStyleSheet(labelStyleSheet);
	basicControlsLayout->addWidget(label, 1, 12);
	basicControlsLayout->setAlignment(label, labelAlignment);

	connect(velocityMapButton, &QPushButton::clicked, this, [this] {
		if( m_track )
		{
			VelocityMappingDialog dialog( m_track, this );
			dialog.exec();
		}
	});

	generalSettingsLayout->addLayout(basicControlsLayout);

	m_tabWidget = new TabWidget("", this, true, true);
	// "-1" :
	// in "TabWidget::addTab", under "Position tab's window", the widget is
	// moved up by 1 pixel
	m_tabWidget->setMinimumHeight(INSTRUMENT_HEIGHT + GRAPHIC_TAB_HEIGHT - 4 - 1);

	// create tab-widgets
	m_ssView = new InstrumentSoundShapingView(m_tabWidget);

	// FUNC tab
	m_instrumentFunctionsView = new QWidget(m_tabWidget);
	auto instrumentFunctionsLayout = new QVBoxLayout(m_instrumentFunctionsView);
	instrumentFunctionsLayout->setContentsMargins(5, 5, 5, 5);
	m_noteStackingView = new InstrumentFunctionNoteStackingView(m_track ? &m_track->m_noteStacking : nullptr);
	m_arpeggioView = new InstrumentFunctionArpeggioView(m_track ? &m_track->m_arpeggio : nullptr);

	instrumentFunctionsLayout->addWidget(m_noteStackingView);
	instrumentFunctionsLayout->addWidget(m_arpeggioView);
	instrumentFunctionsLayout->addStretch();

	// MIDI tab
	m_midiView = new InstrumentMidiIOView(m_tabWidget);

	// FX tab
	m_effectView = new EffectRackView(m_track ? m_track->m_audioBusHandle.effects() : nullptr, m_tabWidget);

	// Tuning tab
	m_tuningView = new InstrumentTuningView(m_track, m_tabWidget);

	m_tabWidget->addTab(m_ssView, tr("Envelope, filter & LFO"), "env_lfo_tab", 1);
	m_tabWidget->addTab(m_instrumentFunctionsView, tr("Chord stacking & arpeggio"), "func_tab", 2);
	m_tabWidget->addTab(m_effectView, tr("Effects"), "fx_tab", 3);
	m_tabWidget->addTab(m_midiView, tr("MIDI"), "midi_tab", 4);
	m_tabWidget->addTab(m_tuningView, tr("Tuning and transposition"), "tuning_tab", 5);

	// setup piano-widget
	m_pianoView = new PianoView(this);
	m_pianoView->setMinimumHeight(PIANO_HEIGHT);
	m_pianoView->setMaximumHeight(PIANO_HEIGHT);

	// setup sizes and policies
	generalSettingsWidget->setMaximumHeight(90);
	generalSettingsWidget->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
	m_tabWidget->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);

	vlayout->addWidget(generalSettingsWidget);
	// Use QWidgetItem explicitly to make the size hint change on instrument changes
	// QLayout::addWidget() uses QWidgetItemV2 with size hint caching
	vlayout->insertItem(1, new QWidgetItem(m_tabWidget));
	vlayout->addWidget(m_pianoView);
	if (_itv && _itv->model())
	{
		setModel(_itv->model());
	}

	QMdiSubWindow* subWin = getGUI()->mainWindow()->addWindowedWidget(this);

	updateInstrumentView();

	// The previous call should have given us a sub window parent. Therefore
	// we can reuse this method.
	updateSubWindow();

	subWin->hide();
}

void InstrumentTrackWindow::resizeEvent(QResizeEvent* event)
{
	/* m_instrumentView->resize(QSize(size().width()-1, maxHeight)); */
	adjustTabSize(m_instrumentView);
	adjustTabSize(m_instrumentFunctionsView);
	adjustTabSize(m_ssView);
	adjustTabSize(m_effectView);
	adjustTabSize(m_midiView);
	adjustTabSize(m_tuningView);
}

InstrumentTrackWindow::~InstrumentTrackWindow()
{
	delete m_instrumentView;

	if (parentWidget())
	{
		parentWidget()->hide();
		parentWidget()->deleteLater();
	}
}

void InstrumentTrackWindow::setInstrumentTrackView(InstrumentTrackView* view)
{
	if (m_itv && view) { m_itv->m_tlb->setChecked(false); }

	m_itv = view;
	m_mixerChannelNumber->setTrackView(m_itv);
	setModel(view ? view->model() : nullptr);
}

void InstrumentTrackWindow::modelChanged()
{
	m_track = castModel<InstrumentTrack>();
	if (!m_track)
	{
		return;
	}

	m_nameLineEdit->setText(m_track->name());

	m_track->disconnect(SIGNAL(nameChanged()), this);
	m_track->disconnect(SIGNAL(instrumentChanged()), this);

	connect(m_track, SIGNAL(nameChanged()), this, SLOT(updateName()));
	connect(m_track, SIGNAL(instrumentChanged()), this, SLOT(updateInstrumentView()));

	m_volumeKnob->setModel(&m_track->m_volumeModel);
	m_panningKnob->setModel(&m_track->m_panningModel);
	m_mixerChannelNumber->setModel(&m_track->m_mixerChannelModel);
	m_midiGroupNumber->setModel(m_track->midiGroupModel());
	m_maxPolyphonyNumber->setModel(m_track->maxPolyphonyModel());
	m_swingSpinBox->setModel(m_track->swingModel());
	m_velocitySensitivitySpinBox->setModel(m_track->velocitySensitivityModel());
	m_velocityRandomSpinBox->setModel(m_track->velocityRandomModel());
	m_pianoView->setModel(&m_track->m_piano);

	if (m_track->instrument() && m_track->instrument()->isBendable())
	{
		m_pitchKnob->setModel(&m_track->m_pitchModel);
		m_pitchRangeSpinBox->setModel(&m_track->m_pitchRangeModel);
		m_pitchKnob->show();
		m_pitchLabel->show();
		m_pitchRangeSpinBox->show();
		m_pitchRangeLabel->show();
	}
	else
	{
		m_pitchKnob->hide();
		m_pitchLabel->hide();
		m_pitchKnob->setModel(nullptr);
		m_pitchRangeSpinBox->hide();
		m_pitchRangeLabel->hide();
	}

	if (m_track->instrument() && m_track->instrument()->isMidiBased())
	{
		m_tuningView->microtunerNotSupportedLabel()->show();
		m_tuningView->microtunerGroupBox()->hide();
		m_track->m_microtuner.enabledModel()->setValue(false);
	}
	else
	{
		m_tuningView->microtunerNotSupportedLabel()->hide();
		m_tuningView->microtunerGroupBox()->show();
	}

	m_ssView->setModel(&m_track->m_soundShaping);
	m_noteStackingView->setModel(&m_track->m_noteStacking);
	m_arpeggioView->setModel(&m_track->m_arpeggio);
	m_midiView->setModel(&m_track->m_midiPort);
	m_effectView->setModel(m_track->m_audioBusHandle.effects());
	m_tuningView->pitchGroupBox()->setModel(&m_track->m_useMasterPitchModel);
	m_tuningView->microtunerGroupBox()->setModel(m_track->m_microtuner.enabledModel());
	m_tuningView->scaleCombo()->setModel(m_track->m_microtuner.scaleModel());
	m_tuningView->keymapCombo()->setModel(m_track->m_microtuner.keymapModel());
	m_tuningView->rangeImportCheckbox()->setModel(m_track->m_microtuner.keyRangeImportModel());
	updateName();

	updateSubWindow();
}

void InstrumentTrackWindow::saveSettingsBtnClicked()
{
	FileDialog sfd(this, tr("Save preset"), "", tr("XML preset file (*.xpf)"));

	QString presetRoot = ConfigManager::inst()->userPresetsDir();
	if (!QDir(presetRoot).exists()) { QDir().mkdir(presetRoot); }
	if (!QDir(presetRoot + m_track->instrumentName()).exists()) { QDir(presetRoot).mkdir(m_track->instrumentName()); }

	sfd.setAcceptMode(FileDialog::AcceptSave);
	sfd.setDirectory(presetRoot + m_track->instrumentName());
	sfd.setFileMode(FileDialog::AnyFile);
	QString fname = m_track->name();
	sfd.selectFile(fname.remove(QRegularExpression(FILENAME_FILTER)));
	sfd.setDefaultSuffix("xpf");

	if (sfd.exec() == QDialog::Accepted && !sfd.selectedFiles().isEmpty() && !sfd.selectedFiles().first().isEmpty())
	{
		DataFile dataFile(DataFile::Type::InstrumentTrackSettings);
		QDomElement& content(dataFile.content());

		m_track->savePreset(dataFile, content);
		// We don't want to save muted & solo settings when we're saving a preset
		content.setAttribute("muted", 0);
		content.setAttribute("solo", 0);
		content.setAttribute("mutedBeforeSolo", 0);
		QString f = sfd.selectedFiles()[0];
		dataFile.writeFile(f);
	}
}

void InstrumentTrackWindow::updateName()
{
	if (!m_track) { return; }
	setWindowTitle(m_track->name().length() > 25 ? (m_track->name().left(24) + "...") : m_track->name());

	if (m_nameLineEdit->text() != m_track->name()) { m_nameLineEdit->setText(m_track->name()); }
}

void InstrumentTrackWindow::updateInstrumentView()
{
	delete m_instrumentView;
	m_instrumentView = nullptr;
	if (m_track && m_track->m_instrument != nullptr)
	{
		m_instrumentView = m_track->m_instrument->createView(m_tabWidget);
		m_tabWidget->addTab(m_instrumentView, tr("Plugin"), "plugin_tab", 0);
		m_tabWidget->setActiveTab(0);

		// If instrument is resizable, unset size constraints on tabs.
		// Otherwise, prevent other tabs from exceeding the size of the
		// instrument tab
		const auto maxSize = m_instrumentView->isResizable()
			? QSize{QWIDGETSIZE_MAX, QWIDGETSIZE_MAX}
			: QSize{
				  std::max(INSTRUMENT_WIDTH,
					  m_instrumentView->sizeHint().isValid() ? m_instrumentView->sizeHint().width()
															 : m_instrumentView->width()),
				  std::max(INSTRUMENT_HEIGHT,
					  m_instrumentView->sizeHint().isValid() ? m_instrumentView->sizeHint().height()
															 : m_instrumentView->maximumHeight()),
			  };
		m_tabWidget->setMaximumSize(maxSize);
		// Individual tabs must also have their maximum widths set,
		// otherwise they will remain wide, and their overflowing contents
		// will get clipped.
		m_ssView->setMaximumSize(maxSize);
		m_instrumentFunctionsView->setMaximumSize(maxSize);
		m_effectView->setMaximumSize(maxSize);
		m_midiView->setMaximumSize(maxSize);
		m_tuningView->setMaximumSize(maxSize);

		m_ssView->setFunctionsHidden(m_track->m_instrument->isSingleStreamed());

		modelChanged();			// Get the instrument window to refresh
		m_track->dataChanged(); // Get the text on the trackButton to change

		adjustTabSize(m_instrumentView);
		m_pianoView->setVisible(m_track->m_instrument->hasNoteInput());
		// adjust window size
		layout()->invalidate();
		resize(sizeHint());
		if (parentWidget()) { parentWidget()->resize(parentWidget()->sizeHint()); }
		update();
		m_instrumentView->update();
		updateSubWindow();
	}
}

void InstrumentTrackWindow::textChanged(const QString& newName)
{
	m_track->setName(newName);
	Engine::getSong()->setModified();
}

void InstrumentTrackWindow::toggleVisibility(bool on)
{
	if (on)
	{
		if (m_instrumentView && m_instrumentView->isResizable())
		{
			auto subWindow = findSubWindowInParents();
			if (subWindow)
			{
				int minW = m_instrumentView->minimumSizeHint().isValid() ? m_instrumentView->minimumSizeHint().width() : 880;
				int minH = m_instrumentView->minimumSizeHint().isValid() ? m_instrumentView->minimumSizeHint().height() : 520;
				if (subWindow->width() < minW || subWindow->height() < minH)
				{
					resize(sizeHint());
					subWindow->resize(subWindow->sizeHint());
				}
			}
		}
		show();
		parentWidget()->show();
		parentWidget()->raise();
	}
	else
	{
		parentWidget()->hide();
		hide();
	}
}

void InstrumentTrackWindow::closeEvent(QCloseEvent* event)
{
	m_itv->setFocus();
	m_itv->m_tlb->setChecked(false);
}

void InstrumentTrackWindow::focusInEvent(QFocusEvent*)
{
	if (m_pianoView->isVisible()) { m_pianoView->setFocus(); }
}

void InstrumentTrackWindow::dragEnterEventGeneric(QDragEnterEvent* event)
{ StringPairDrag::processDragEnterEvent(event, "instrument,presetfile,pluginpresetfile"); }

void InstrumentTrackWindow::dragEnterEvent(QDragEnterEvent* event)
{ dragEnterEventGeneric(event); }

void InstrumentTrackWindow::dropEvent(QDropEvent* event)
{
	QString type = StringPairDrag::decodeKey(event);
	QString value = StringPairDrag::decodeValue(event);

	if (type == "instrument")
	{
		m_track->loadInstrument(value, nullptr, true /* DnD */);

		Engine::getSong()->setModified();

		event->accept();
		setFocus();
	}
	else if (type == "presetfile")
	{
		DataFile dataFile(value);
		m_track->replaceInstrument(dataFile);
		event->accept();
		setFocus();
	}
	else if (type == "pluginpresetfile")
	{
		const QString ext = FileItem::extension(value);
		Instrument* i = m_track->instrument();

		if (!i->descriptor()->supportsFileType(ext))
		{
			PluginFactory::PluginInfoAndKey piakn = getPluginFactory()->pluginSupportingExtension(ext);
			i = m_track->loadInstrument(piakn.info.name(), &piakn.key);
		}

		i->loadFile(value);

		event->accept();
		setFocus();
	}
	updateSubWindow();
}

void InstrumentTrackWindow::saveSettings(QDomDocument& doc, QDomElement& thisElement)
{
	thisElement.setAttribute("tab", m_tabWidget->activeTab());
	MainWindow::saveWidgetState(this, thisElement);
}

void InstrumentTrackWindow::loadSettings(const QDomElement& thisElement)
{
	m_tabWidget->setActiveTab(thisElement.attribute("tab").toInt());
	MainWindow::restoreWidgetState(this, thisElement);
	if (isVisible()) { m_itv->m_tlb->setChecked(true); }
}

void InstrumentTrackWindow::viewInstrumentInDirection(int d)
{
	// helper routine for viewNextInstrument, viewPrevInstrument
	// d=-1 to view the previous instrument,
	// d=+1 to view the next instrument

	const QList<TrackView*>& trackViews = m_itv->trackContainerView()->trackViews();
	int idxOfMe = trackViews.indexOf(m_itv);

	// search for the next InstrumentTrackView (i.e. skip AutomationViews, etc)
	// sometimes, the next InstrumentTrackView may already be open, in which case
	//   replace our window contents with the *next* closed Instrument Track and
	//   give focus to the InstrumentTrackView we skipped.
	int idxOfNext = idxOfMe;
	InstrumentTrackView* newView = nullptr;
	InstrumentTrackView* bringToFront = nullptr;
	do
	{
		idxOfNext = (idxOfNext + d + trackViews.size()) % trackViews.size();
		newView = dynamic_cast<InstrumentTrackView*>(trackViews[idxOfNext]);
		// the window that should be brought to focus is the FIRST InstrumentTrackView that comes after us
		if (bringToFront == nullptr && newView != nullptr) { bringToFront = newView; }
		// if the next instrument doesn't have an active window, then exit loop & load that one into our window.
		if (newView != nullptr && !newView->m_tlb->isChecked()) { break; }
	} while (idxOfNext != idxOfMe);

	// avoid reloading the window if there is only one instrument, as that will just change the active tab
	if (idxOfNext != idxOfMe)
	{
		const auto sourceSubwin = static_cast<SubWindow*>(parentWidget());
		const auto targetSubwin = static_cast<SubWindow*>(newView->getInstrumentTrackWindow()->parentWidget());
		QWidget* sourceWidget;
		QWidget* targetWidget;

		// set widgets we move and get our position from
		if (sourceSubwin->isDetached())
		{
			sourceWidget = this;
			targetWidget = newView->getInstrumentTrackWindow();
		}
		else
		{
			sourceWidget = parentWidget();
			targetWidget = newView->getInstrumentTrackWindow()->parentWidget();
		}

		// save current window pos and then hide the window by unchecking its button in the track list
		QPoint curPos = sourceWidget->pos();
		m_itv->m_tlb->setChecked(false);

		// enable the new window by checking its track list button & moving it to where our window just was
		newView->m_tlb->setChecked(true);

		// sync detached state with current widget like we do with position
		targetSubwin->setDetached(sourceSubwin->isDetached());

		targetWidget->move(curPos);

		// scroll the SongEditor/PatternEditor to make sure the new trackview label is visible
		bringToFront->trackContainerView()->scrollToTrackView(bringToFront);

		// get the instrument window to refresh
		modelChanged();
	}
	Q_ASSERT(bringToFront);
	bringToFront->getInstrumentTrackWindow()->setFocus();

	updateSubWindow();
}

void InstrumentTrackWindow::viewNextInstrument()
{ viewInstrumentInDirection(+1); }
void InstrumentTrackWindow::viewPrevInstrument()
{ viewInstrumentInDirection(-1); }

void InstrumentTrackWindow::adjustTabSize(QWidget* w)
{
	if (!w) { return; }
	// "-1" :
	// in "TabWidget::addTab", under "Position tab's window", the widget is
	// moved up by 1 pixel
	w->resize(width() - 4, height() - 180);
	w->update();
}

QMdiSubWindow* InstrumentTrackWindow::findSubWindowInParents()
{
	// TODO Move to helper? Does not seem to be provided by Qt.
	auto p = parentWidget();

	while (p != nullptr)
	{
		auto mdiSubWindow = dynamic_cast<QMdiSubWindow*>(p);
		if (mdiSubWindow) { return mdiSubWindow; }
		else
		{
			p = p->parentWidget();
		}
	}

	return nullptr;
}

void InstrumentTrackWindow::updateSubWindow()
{
	auto subWindow = findSubWindowInParents();
	if (subWindow && m_instrumentView)
	{
		const auto instrumentViewResizable = m_instrumentView->isResizable();

		if (instrumentViewResizable)
		{
			const auto extraSpace = QSize(12, 208);
			const auto minSize = m_instrumentView->minimumSizeHint().isValid()
				? m_instrumentView->minimumSizeHint() + extraSpace
				: (m_instrumentView->minimumSize().isValid() && m_instrumentView->minimumSize() != QSize(0, 0)
					  ? m_instrumentView->minimumSize() + extraSpace
					  : QSize(INSTRUMENT_WIDTH, INSTRUMENT_HEIGHT + 208));
			setMinimumSize(minSize);
			setMaximumSize(QSize(QWIDGETSIZE_MAX, QWIDGETSIZE_MAX));

			resize(sizeHint());
			subWindow->resize(subWindow->sizeHint());
		}
		else
		{
			setFixedSize(sizeHint());

			// The sub window might be reused from an instrument that was maximized. Show the sub window
			// as normal, i.e. not maximized, if the instrument view is not resizable.
			if (subWindow->isMaximized()) { subWindow->showNormal(); }
			subWindow->resize(subWindow->sizeHint());
		}

		subWindow->setWindowFlag(Qt::WindowMaximizeButtonHint, instrumentViewResizable);

		// TODO This is only needed if the sub window is implemented with LMMS' own SubWindow class.
		// If an QMdiSubWindow is used everything works automatically. It seems that SubWindow is
		// missing some implementation details that QMdiSubWindow has.
		auto subWin = dynamic_cast<SubWindow*>(subWindow);
		if (subWin) { subWin->updateTitleBar(); }
	}
}

} // namespace lmms::gui

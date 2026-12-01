/*
 * MixerView.cpp - effect-mixer-view for LMMS
 *
 * Copyright (c) 2008-2014 Tobias Doerffel <tobydox/at/users.sourceforge.net>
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

#include "MixerView.h"

#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLayout>
#include <QLineEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QStyle>
#include <QKeyEvent>
#include <QStackedLayout>
#include <QStackedWidget>
#include <QToolButton>
#include <QVBoxLayout>

#include "ConfigManager.h"
#include "EffectRackView.h"
#include "Engine.h"
#include "Fader.h"
#include "GuiApplication.h"
#include "Knob.h"
#include "InstrumentTrack.h"
#include "MainWindow.h"
#include "Mixer.h"
#include "MixerChannelView.h"
#include "Oscilloscope.h"
#include "PatternStore.h"
#include "PluginFactory.h"
#include "SampleTrack.h"
#include "SendButtonIndicator.h"
#include "Song.h"
#include "SubWindow.h"
#include "TrackContainer.h" // For TrackContainer::TrackList typedef
#include "embed.h"

namespace lmms::gui
{


MixerView::MixerView(Mixer* mixer) :
	QWidget(),
	ModelView(nullptr, this),
	SerializingObjectHook(),
	m_mixer(mixer)
{
	mixer->setHook(this);

	//QPalette pal = palette();
	//pal.setColor(QPalette::Window, QColor(72, 76, 88));
	//setPalette(pal);

	setAutoFillBackground(true);

	setWindowTitle(tr("Mixer"));
	setWindowIcon(embed::getIconPixmap("mixer"));

	// Root layout: top strip (oscilloscope + default-FX button) above the
	// original horizontal channel layout.
	auto rootLayout = new QVBoxLayout{this};
	rootLayout->setContentsMargins(0, 0, 0, 0);
	rootLayout->setSpacing(0);

	auto topBar = new QWidget{this};
	auto topLayout = new QHBoxLayout{topBar};
	topLayout->setContentsMargins(4, 2, 4, 2);
	topLayout->setSpacing(4);

	m_scopeButton = new QToolButton{topBar};
	m_scopeButton->setText(QStringLiteral("SCOPE"));
	m_scopeButton->setToolTip(tr("Toggle the master oscilloscope above the mixer channels"));
	m_scopeButton->setCheckable(true);
	m_scopeButton->setAutoRaise(true);
	m_scopeButton->setFocusPolicy(Qt::NoFocus);
	connect(m_scopeButton, &QToolButton::toggled, this, &MixerView::toggleScope);
	topLayout->addWidget(m_scopeButton);

	m_scope = new Oscilloscope{topBar};
	m_scope->setFixedHeight(64);
	m_scope->hide();
	topLayout->addWidget(m_scope, 1);

	m_scopeChannelCombo = new QComboBox{topBar};
	m_scopeChannelCombo->setToolTip(tr("Oscilloscope source: master output or a mixer channel"));
	m_scopeChannelCombo->setFocusPolicy(Qt::NoFocus);
	m_scopeChannelCombo->setSizeAdjustPolicy(QComboBox::AdjustToContents);
	connect(m_scopeChannelCombo, &QComboBox::currentIndexChanged,
		this, &MixerView::applyScopeChannelSelection);
	topLayout->addWidget(m_scopeChannelCombo);

	auto fxDefaultsButton = new QToolButton{topBar};
	fxDefaultsButton->setText(QStringLiteral("Chan FX…"));
	fxDefaultsButton->setToolTip(tr("Choose up to 4 default effects inserted into every new mixer channel"));
	fxDefaultsButton->setAutoRaise(true);
	fxDefaultsButton->setFocusPolicy(Qt::NoFocus);
	connect(fxDefaultsButton, &QToolButton::clicked, this, &MixerView::configureDefaultEffects);
	topLayout->addWidget(fxDefaultsButton);

	rootLayout->addWidget(topBar);

	auto bodyWidget = new QWidget{this};

	// main-layout
	auto ml = new QHBoxLayout{bodyWidget};

	// Set margins
	ml->setContentsMargins(0, 4, 0, 0);

	// Channel area
	m_channelAreaWidget = new QWidget;
	chLayout = new QHBoxLayout(m_channelAreaWidget);
	chLayout->setSizeConstraint(QLayout::SetMinimumSize);
	chLayout->setSpacing(0);
	chLayout->setContentsMargins(0, 0, 0, 0);
	chLayout->setAlignment(Qt::AlignLeft);
	m_channelAreaWidget->setLayout(chLayout);

	// create rack layout before creating the first channel
	m_racksWidget = new QWidget;
	m_racksLayout = new QStackedLayout(m_racksWidget);
	m_racksLayout->setContentsMargins(0, 0, 0, 0);
	m_racksWidget->setLayout(m_racksLayout);

	// add master channel
	m_mixerChannelViews.resize(mixer->numChannels());
	MixerChannelView * masterView = new MixerChannelView(this, this, 0);
	connectToSoloAndMute(0);
	m_mixerChannelViews[0] = masterView;

	m_racksLayout->addWidget(m_mixerChannelViews[0]->m_effectRackView);

	ml->addWidget(masterView, 0);

	auto mixerChannelSize = masterView->sizeHint();

	// add mixer channels
	for (int i = 1; i < m_mixerChannelViews.size(); ++i)
	{
		m_mixerChannelViews[i] = new MixerChannelView(m_channelAreaWidget, this, i);
		connectToSoloAndMute(i);
		chLayout->addWidget(m_mixerChannelViews[i]);
	}

	// add the scrolling section to the main layout
	// class solely for scroll area to pass key presses down
	class ChannelArea : public QScrollArea
	{
		public:
			ChannelArea(QWidget* parent, MixerView* mv) :
				QScrollArea(parent), m_mv(mv) {}
			~ChannelArea() override = default;
			void keyPressEvent(QKeyEvent* e) override
			{
				m_mv->keyPressEvent(e);
			}
		private:
			MixerView* m_mv;
	};
	channelArea = new ChannelArea(this, this);
	channelArea->setWidget(m_channelAreaWidget);
	channelArea->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	channelArea->setFrameStyle(QFrame::NoFrame);
	channelArea->setMinimumWidth(mixerChannelSize.width() * 6);
	channelArea->setWidgetResizable(true);

	int const scrollBarExtent = style()->pixelMetric(QStyle::PM_ScrollBarExtent);
	channelArea->setMinimumHeight(mixerChannelSize.height() + scrollBarExtent);

	ml->addWidget(channelArea, 1);

	// show the add new mixer channel button
	auto newChannelBtn = new QPushButton(embed::getIconPixmap("new_channel"), QString(), this);
	newChannelBtn->setObjectName("newChannelBtn");
	newChannelBtn->setSizePolicy(QSizePolicy::MinimumExpanding, QSizePolicy::Expanding);
	newChannelBtn->setFixedWidth(mixerChannelSize.width());
	newChannelBtn->setFocusPolicy(Qt::NoFocus);
	connect(newChannelBtn, SIGNAL(clicked()), this, SLOT(addNewChannel()));
	ml->addWidget(newChannelBtn, 0);


	// add the stacked layout for the effect racks of mixer channels
	ml->addWidget(m_racksWidget);

	rootLayout->addWidget(bodyWidget, 1);

	setCurrentMixerChannel(m_mixerChannelViews[0]);

	updateGeometry();

	// Restore the oscilloscope toggle state from the last session.
	m_scopeButton->setChecked( ConfigManager::inst()->value( "mixer", "showscope", "0" ).toInt() != 0 );
	updateScopeChannelSelector();

	auto* mainWindow = getGUI()->mainWindow();

	// timer for updating faders
	connect(mainWindow, &MainWindow::periodicUpdate, this, &MixerView::updateFaders);

	layout()->setSizeConstraint(QLayout::SetMinimumSize);

	// add ourself to workspace
	mainWindow->addWindowedWidget(this);

	parentWidget()->setAttribute(Qt::WA_DeleteOnClose, false);
	parentWidget()->move(5, 310);

	// we want to receive dataChanged-signals in order to update
	setModel(mixer);
}




int MixerView::addNewChannel()
{
	// add new mixer channel and redraw the form.
	Mixer * mix = getMixer();

	int newChannelIndex = mix->createChannel();
	m_mixerChannelViews.push_back(new MixerChannelView(m_channelAreaWidget, this, newChannelIndex));
	connectToSoloAndMute(newChannelIndex);
	chLayout->addWidget(m_mixerChannelViews[newChannelIndex]);
	m_racksLayout->addWidget(m_mixerChannelViews[newChannelIndex]->m_effectRackView);

	updateMixerChannel(newChannelIndex);

	updateMaxChannelSelector();
	updateScopeChannelSelector();

	return newChannelIndex;
}


void MixerView::refreshDisplay()
{
	// delete all views and re-add them
	for (int i = 1; i<m_mixerChannelViews.size(); ++i)
	{
		// First disconnect from the solo/mute models.
		disconnectFromSoloAndMute(i);

		auto * mixerChannelView = m_mixerChannelViews[i];
		chLayout->removeWidget(mixerChannelView);
		m_racksLayout->removeWidget(mixerChannelView->m_effectRackView);

		delete mixerChannelView;
	}
	m_channelAreaWidget->adjustSize();

	// re-add the views
	m_mixerChannelViews.resize(getMixer()->numChannels());
	for (int i = 1; i < m_mixerChannelViews.size(); ++i)
	{
		m_mixerChannelViews[i] = new MixerChannelView(m_channelAreaWidget, this, i);
		connectToSoloAndMute(i);

		chLayout->addWidget(m_mixerChannelViews[i]);
		m_racksLayout->addWidget(m_mixerChannelViews[i]->m_effectRackView);
	}

	// set selected mixer channel to 0
	setCurrentMixerChannel(0);

	// update all mixer lines
	for (int i = 0; i < m_mixerChannelViews.size(); ++i)
	{
		updateMixerChannel(i);
	}

	updateMaxChannelSelector();
	updateScopeChannelSelector();
}


// update the and max. channel number for every instrument
void MixerView::updateMaxChannelSelector()
{
	const TrackContainer::TrackList& songTracks = Engine::getSong()->tracks();
	const TrackContainer::TrackList& patternStoreTracks = Engine::patternStore()->tracks();

	for (const auto& trackList : {songTracks, patternStoreTracks})
	{
		for (const auto& track : trackList)
		{
			if (track->type() == Track::Type::Instrument)
			{
				auto inst = (InstrumentTrack*)track;
				inst->mixerChannelModel()->setRange(0,
					m_mixerChannelViews.size()-1,1);
			}
			else if (track->type() == Track::Type::Sample)
			{
				auto strk = (SampleTrack*)track;
				strk->mixerChannelModel()->setRange(0,
					m_mixerChannelViews.size()-1,1);
			}
		}
	}
}


void MixerView::saveSettings(QDomDocument& doc, QDomElement& domElement)
{
	MainWindow::saveWidgetState(this, domElement);
}




void MixerView::loadSettings(const QDomElement& domElement)
{
	MainWindow::restoreWidgetState(this, domElement);
}





void MixerView::toggledSolo()
{
	getMixer()->toggledSolo();

	updateAllMixerChannels();
}


void MixerView::toggledMute()
{
	updateAllMixerChannels();
}

Mixer* MixerView::getMixer() const
{
	return m_mixer;
}

void MixerView::updateAllMixerChannels()
{
	for (int i = 0; i < m_mixerChannelViews.size(); ++i)
	{
		m_mixerChannelViews[i]->update();
	}
}

void MixerView::connectToSoloAndMute(int channelIndex)
{
	auto * mixerChannel = getMixer()->mixerChannel(channelIndex);

	connect(&mixerChannel->m_muteModel, &BoolModel::dataChanged, this, &MixerView::toggledMute, Qt::DirectConnection);
	connect(&mixerChannel->m_soloModel, &BoolModel::dataChanged, this, &MixerView::toggledSolo, Qt::DirectConnection);
}

void MixerView::disconnectFromSoloAndMute(int channelIndex)
{
	auto * mixerChannel = getMixer()->mixerChannel(channelIndex);

	disconnect(&mixerChannel->m_muteModel, &BoolModel::dataChanged, this, &MixerView::toggledMute);
	disconnect(&mixerChannel->m_soloModel, &BoolModel::dataChanged, this, &MixerView::toggledSolo);
}


void MixerView::setCurrentMixerChannel(MixerChannelView* channel)
{
	// select
	m_currentMixerChannel = channel;
	m_racksLayout->setCurrentWidget(m_mixerChannelViews[channel->channelIndex()]->m_effectRackView);

	// set up send knob
	for (int i = 0; i < m_mixerChannelViews.size(); ++i)
	{
		updateMixerChannel(i);
	}
}


void MixerView::updateMixerChannel(int index)
{
	const auto mixer = getMixer();

	const auto currentIndex = m_currentMixerChannel->channelIndex();
	const auto thisLine = m_mixerChannelViews[index];
	thisLine->setToolTip(getMixer()->mixerChannel(index)->m_name);

	const auto sendModelCurrentToThis = mixer->channelSendModel(currentIndex, index);
	if (sendModelCurrentToThis == nullptr)
	{
		thisLine->m_sendKnob->setVisible(false);
		thisLine->m_sendArrow->setVisible(false);
	}
	else
	{
		thisLine->m_sendKnob->setVisible(true);
		thisLine->m_sendKnob->setModel(sendModelCurrentToThis);
		thisLine->m_sendArrow->setVisible(true);
	}

	const auto sendModelThisToCurrent = mixer->channelSendModel(index, currentIndex);
	if (sendModelThisToCurrent)
	{
		thisLine->m_receiveArrowOrSendButton->setVisible(true);
		thisLine->m_receiveArrowOrSendButton->setCurrentIndex(thisLine->m_receiveArrowStackedIndex);
	}
	else
	{
		thisLine->m_receiveArrowOrSendButton->setVisible(!mixer->isInfiniteLoop(currentIndex, index));
		thisLine->m_receiveArrowOrSendButton->setCurrentIndex(thisLine->m_sendButtonStackedIndex);
	}

	thisLine->m_sendButton->updateLightStatus();
	thisLine->m_renameLineEdit->setText(thisLine->elideName(thisLine->mixerChannel()->m_name));
	thisLine->update();
}


void MixerView::deleteChannel(int index)
{
	// can't delete master
	if (index == 0) return;

	// Disconnect from the solo/mute models of the channel we are about to delete
	disconnectFromSoloAndMute(index);

	// remember selected line
	int selLine = m_currentMixerChannel->channelIndex();

	Mixer* mixer = getMixer();
	// in case the deleted channel is soloed or the remaining
	// channels will be left in a muted state
	mixer->clearChannel(index);

	// delete the real channel
	mixer->deleteChannel(index);

	chLayout->removeWidget(m_mixerChannelViews[index]);
	m_racksLayout->removeWidget(m_mixerChannelViews[index]);
	// delete MixerChannelView later to prevent a crash when deleting from context menu
	m_mixerChannelViews[index]->hide();
	m_mixerChannelViews[index]->deleteLater();
	m_channelAreaWidget->adjustSize();

	// make sure every channel knows what index it is
	for (int i = index + 1; i < m_mixerChannelViews.size(); ++i)
	{
		m_mixerChannelViews[i]->setChannelIndex(i - 1);
	}
	m_mixerChannelViews.remove(index);

	// select the next channel
	if (selLine >= m_mixerChannelViews.size())
	{
		selLine = m_mixerChannelViews.size() - 1;
	}
	setCurrentMixerChannel(selLine);

	updateMaxChannelSelector();
	updateScopeChannelSelector();
}

void MixerView::deleteUnusedChannels()
{
	Mixer* mix = getMixer();

	// Check all channels except master, delete those with no incoming sends
	for (int i = m_mixerChannelViews.size() - 1; i > 0; --i)
	{
		if (!mix->isChannelInUse(i))
		{
			deleteChannel(i);
		}
	}
}

void MixerView::moveChannelLeft(int index)
{
	// can't move master or first channel left or last channel right
	if (index <= 1 || index >= m_mixerChannelViews.size()) { return; }

	m_mixer->moveChannelLeft(index);

	const auto layoutIndex = chLayout->indexOf(m_mixerChannelViews[index]);
	assert(layoutIndex >= 1);

	chLayout->removeWidget(m_mixerChannelViews[index]);
	chLayout->insertWidget(layoutIndex - 1, m_mixerChannelViews[index]);

	m_mixerChannelViews[index]->setChannelIndex(index - 1);
	m_mixerChannelViews[index - 1]->setChannelIndex(index);
	std::swap(m_mixerChannelViews[index - 1], m_mixerChannelViews[index]);
}



void MixerView::moveChannelRight(int index)
{
	moveChannelLeft(index + 1);
}


void MixerView::renameChannel(int index)
{
	m_mixerChannelViews[index]->renameChannel();
}



void MixerView::keyPressEvent(QKeyEvent * e)
{
	auto adjustCurrentFader = [this](const Qt::KeyboardModifiers& modifiers, Fader::AdjustmentDirection direction)
	{
		auto* mixerChannel = currentMixerChannel();

		if (mixerChannel)
		{
			mixerChannel->fader()->adjust(modifiers, direction);
		}
	};

	switch(e->key())
	{
		case Qt::Key_Delete:
			deleteChannel(m_currentMixerChannel->channelIndex());
			break;
		case Qt::Key_Left:
			if (e->modifiers() & Qt::AltModifier)
			{
				moveChannelLeft(m_currentMixerChannel->channelIndex());
			}
			else
			{
				// select channel to the left
				setCurrentMixerChannel(m_currentMixerChannel->channelIndex() - 1);
			}
			break;
		case Qt::Key_Right:
			if (e->modifiers() & Qt::AltModifier)
			{
				moveChannelRight(m_currentMixerChannel->channelIndex());
			}
			else
			{
				// select channel to the right
				setCurrentMixerChannel(m_currentMixerChannel->channelIndex() + 1);
			}
			break;
		case Qt::Key_Up:
		case Qt::Key_Plus:
			adjustCurrentFader(e->modifiers(), Fader::AdjustmentDirection::Up);
			break;
		case Qt::Key_Down:
		case Qt::Key_Minus:
			adjustCurrentFader(e->modifiers(), Fader::AdjustmentDirection::Down);
			break;
		case Qt::Key_Insert:
			if (e->modifiers() & Qt::ShiftModifier)
			{
				addNewChannel();
			}
			break;
		case Qt::Key_Enter:
		case Qt::Key_Return:
		case Qt::Key_F2:
			renameChannel(m_currentMixerChannel->channelIndex());
			break;
		default:
			e->ignore();
			break;
	}
}



void MixerView::setCurrentMixerChannel(int channel)
{
	if (channel >= 0 && channel < m_mixerChannelViews.size())
	{
		setCurrentMixerChannel(m_mixerChannelViews[channel]);
	}
}



void MixerView::clear()
{
	for (auto i = m_mixerChannelViews.size() - 1; i > 0; --i) { deleteChannel(i); }
	getMixer()->clearChannel(0);

	m_mixerChannelViews[0]->reset();

	refreshDisplay();
}




void MixerView::updateFaders()
{
	Mixer * m = getMixer();

	for (int i = 0; i < m_mixerChannelViews.size(); ++i)
	{
		const float opl = m_mixerChannelViews[i]->m_fader->getPeak_L();
		const float opr = m_mixerChannelViews[i]->m_fader->getPeak_R();
		const float fallOff = 1.25;
		if (m->mixerChannel(i)->m_peakLeft >= opl/fallOff)
		{
			m_mixerChannelViews[i]->m_fader->setPeak_L(m->mixerChannel(i)->m_peakLeft);
			// Set to -1 so later we'll know if this value has been refreshed yet.
			m->mixerChannel(i)->m_peakLeft = -1;
		}
		else if (m->mixerChannel(i)->m_peakLeft != -1)
		{
			m_mixerChannelViews[i]->m_fader->setPeak_L(opl/fallOff);
		}

		if (m->mixerChannel(i)->m_peakRight >= opr/fallOff)
		{
			m_mixerChannelViews[i]->m_fader->setPeak_R(m->mixerChannel(i)->m_peakRight);
			// Set to -1 so later we'll know if this value has been refreshed yet.
			m->mixerChannel(i)->m_peakRight = -1;
		}
		else if (m->mixerChannel(i)->m_peakRight != -1)
		{
			m_mixerChannelViews[i]->m_fader->setPeak_R(opr/fallOff);
		}
	}
}


void MixerView::toggleScope(bool on)
{
	if( m_scope == nullptr ) { return; }

	m_scope->setActive( on );
	m_scope->setVisible( on );

	ConfigManager::inst()->setValue( "mixer", "showscope", on ? "1" : "0" );
	ConfigManager::inst()->saveConfigFile();
}


void MixerView::updateScopeChannelSelector()
{
	if( m_scopeChannelCombo == nullptr ) { return; }

	const int previous = ConfigManager::inst()->value( "mixer", "scopechannel", "0" ).toInt();

	m_scopeChannelCombo->blockSignals( true );
	m_scopeChannelCombo->clear();
	m_scopeChannelCombo->addItem( tr( "Master (output)" ), 0 );

	for( int i = 1; i < getMixer()->numChannels(); ++i )
	{
		MixerChannel* ch = getMixer()->mixerChannel( i );
		QString name = ( ch != nullptr && !ch->m_name.isEmpty() )
			? ch->m_name : tr( "Channel %1" ).arg( i );
		m_scopeChannelCombo->addItem( QStringLiteral( "%1 — %2" ).arg( i ).arg( name ), i );
	}

	const int maxIndex = getMixer()->numChannels() - 1;
	const int wanted = qBound( 0, previous, maxIndex );
	const int row = m_scopeChannelCombo->findData( wanted );
	m_scopeChannelCombo->setCurrentIndex( row >= 0 ? row : 0 );
	m_scopeChannelCombo->blockSignals( false );

	applyScopeChannelSelection();
}


void MixerView::applyScopeChannelSelection()
{
	if( m_scopeChannelCombo == nullptr || m_scope == nullptr ) { return; }

	const int channel = m_scopeChannelCombo->currentData().toInt();
	getMixer()->setScopeChannelIndex( channel );
	m_scope->setScopeChannel( channel );

	ConfigManager::inst()->setValue( "mixer", "scopechannel", QString::number( channel ) );
	ConfigManager::inst()->saveConfigFile();
}


void MixerView::configureDefaultEffects()
{
	// Collect insertable effect plugins (skip sub-plugin-featured ones,
	// which need an extra key this simple list cannot express).
	QStringList internalNames;
	QStringList displayNames;
	for( const auto& info : getPluginFactory()->pluginInfos() )
	{
		// Only standalone effects: plugins with sub-plugin features (VST,
		// LV2, Carla, ...) require a SubPluginFeatures::Key at instantiation
		// and Mixer::createChannel passes nullptr, which crashes inside the
		// plugin's lmms_plugin_main hook.
		if( info.type != Plugin::Type::Effect || info.hasSubPluginFeatures )
		{
			continue;
		}
		internalNames << info.internalName;
		displayNames << info.displayName;
	}

	QDialog dlg( this );
	dlg.setWindowTitle( tr( "Default channel effects" ) );

	auto* form = new QFormLayout( &dlg );
	QComboBox* combos[4];
	const QString saved = ConfigManager::inst()->value( "mixer", "defaultfx" );
	const QStringList savedNames = saved.split( ';', Qt::SkipEmptyParts );

	for( int i = 0; i < 4; ++i )
	{
		auto* combo = new QComboBox( &dlg );
		combo->setEditable( true );
		combo->addItem( QString() ); // empty = no default effect
		for( int j = 0; j < internalNames.size(); ++j )
		{
			combo->addItem( displayNames[j], internalNames[j] );
		}
		if( i < savedNames.size() )
		{
			const int idx = internalNames.indexOf( savedNames[i] );
			if( idx >= 0 ) { combo->setCurrentIndex( idx + 1 ); }
			else { combo->setCurrentText( savedNames[i] ); }
		}
		form->addRow( tr( "Slot %1" ).arg( i + 1 ), combo );
		combos[i] = combo;
	}

	auto* buttons = new QDialogButtonBox( QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg );
	connect( buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept );
	connect( buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject );
	form->addRow( buttons );

	if( dlg.exec() != QDialog::Accepted ) { return; }

	QStringList chosen;
	for( int i = 0; i < 4; ++i )
	{
		const QVariant data = combos[i]->currentData();
		QString name = data.isValid() ? data.toString() : combos[i]->currentText().trimmed();
		if( !name.isEmpty() && !chosen.contains( name ) )
		{
			chosen << name;
		}
	}

	ConfigManager::inst()->setValue( "mixer", "defaultfx", chosen.join( ';' ) );
	ConfigManager::inst()->saveConfigFile();
}


} // namespace lmms::gui

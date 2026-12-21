/*
 * EffectControlDialog.cpp - base-class for effect-dialogs for displaying
 *                           and editing control port values
 *
 * Copyright (c) 2006-2009 Tobias Doerffel <tobydox/at/users.sourceforge.net>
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
 * License along with this program (see COPYING); if not, write to
 * the Free Software Foundation, Inc., 51 Franklin Street, Fifth Floor,
 * Boston, MA 02110-1301 USA.
 *
 */

#include "EffectControlDialog.h"

#include <QContextMenuEvent>
#include <QMenu>
#include <QMdiSubWindow>

#include "AudioBusHandle.h"
#include "Effect.h"
#include "EffectChain.h"
#include "EffectControls.h"
#include "EffectRackView.h"
#include "Engine.h"
#include "GuiApplication.h"
#include "InstrumentTrack.h"
#include "InstrumentTrackView.h"
#include "InstrumentTrackWindow.h"
#include "MainWindow.h"
#include "Mixer.h"
#include "MixerChannelView.h"
#include "MixerView.h"
#include "SampleTrack.h"
#include "SampleTrackView.h"
#include "SampleTrackWindow.h"
#include "Song.h"
#include "SongEditor.h"
#include "TabWidget.h"

namespace lmms::gui
{

EffectControlDialog::EffectControlDialog(EffectControls* controls)
	: QWidget{nullptr}
	, ModelView{controls, this}
	, m_effectControls{controls}
{
	setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Preferred);
	updateWindowTitle();
}

void EffectControlDialog::showEvent(QShowEvent* event)
{
	updateWindowTitle();
	QWidget::showEvent(event);
	if (m_effectControls != nullptr) { m_effectControls->setViewVisible(true); }
}

void EffectControlDialog::hideEvent(QHideEvent* event)
{
	QWidget::hideEvent(event);
	if (m_effectControls != nullptr) { m_effectControls->setViewVisible(false); }
}

QString EffectControlDialog::ownerDescription() const
{
	if (m_effectControls == nullptr) { return {}; }
	const Effect* effect = m_effectControls->effect();
	const EffectChain* chain = effect != nullptr ? effect->effectChain() : nullptr;
	if (chain == nullptr) { return {}; }

	// Mixer channel effects (including the master channel).
	if (Mixer* mixer = Engine::mixer())
	{
		for (int i = 0; i < static_cast<int>(mixer->numChannels()); ++i)
		{
			MixerChannel* channel = mixer->mixerChannel(i);
			if (channel == nullptr || &channel->m_fxChain != chain) { continue; }
			if (channel->isMaster())
			{
				return channel->m_name.isEmpty()
					? tr("Master")
					: tr("Master (%1)").arg(channel->m_name);
			}
			return channel->m_name.isEmpty()
				? tr("Mixer channel %1").arg(i)
				: tr("Mixer channel %1 (%2)").arg(i).arg(channel->m_name);
		}
	}

	// Track effects: show the track and the mixer channel it is routed to.
	if (Song* song = Engine::getSong())
	{
		for (Track* track : song->tracks())
		{
			AudioBusHandle* bus = nullptr;
			if (auto* instrumentTrack = dynamic_cast<InstrumentTrack*>(track))
			{
				bus = instrumentTrack->audioBusHandle();
			}
			else if (auto* sampleTrack = dynamic_cast<SampleTrack*>(track))
			{
				bus = sampleTrack->audioBusHandle();
			}
			if (bus == nullptr || bus->effects() != chain) { continue; }

			QString result = tr("Track: %1").arg(track->name());
			if (Mixer* mixer = Engine::mixer())
			{
				const int destination = static_cast<int>(bus->nextMixerChannel());
				MixerChannel* channel = destination >= 0 && destination < static_cast<int>(mixer->numChannels())
					? mixer->mixerChannel(destination) : nullptr;
				if (channel != nullptr)
				{
					const QString mixerName = channel->isMaster()
						? tr("Master") : tr("%1").arg(destination);
					result += channel->m_name.isEmpty()
						? tr(" → Mixer: %1").arg(mixerName)
						: tr(" → Mixer: %1 (%2)").arg(mixerName).arg(channel->m_name);
				}
			}
			return result;
		}
	}

	return {};
}

void EffectControlDialog::updateWindowTitle()
{
	if (m_effectControls == nullptr) { return; }
	const Effect* effect = m_effectControls->effect();
	const QString effectName = effect != nullptr ? effect->displayName() : QString();
	const QString owner = ownerDescription();
	const QString title = owner.isEmpty() ? effectName : QStringLiteral("%1 — %2").arg(effectName, owner);
	setWindowTitle(title);

	// Keep the enclosing MDI sub-window title in sync (it does not always
	// follow an already embedded widget's title change on every platform).
	for (QWidget* parent = parentWidget(); parent != nullptr; parent = parent->parentWidget())
	{
		if (auto* mdi = qobject_cast<QMdiSubWindow*>(parent))
		{
			mdi->setWindowTitle(title);
			break;
		}
	}
}

void EffectControlDialog::jumpToRack()
{
	if (m_effectControls == nullptr) { return; }
	const Effect* effect = m_effectControls->effect();
	if (effect == nullptr) { return; }
	EffectChain* chain = effect->effectChain();
	if (chain == nullptr) { return; }

	GuiApplication* gui = getGUI();
	if (gui == nullptr || gui->mainWindow() == nullptr) { return; }

	// Mixer channel effects (including the master channel).
	if (Mixer* mixer = Engine::mixer())
	{
		for (int i = 0; i < static_cast<int>(mixer->numChannels()); ++i)
		{
			MixerChannel* channel = mixer->mixerChannel(i);
			if (channel == nullptr || &channel->m_fxChain != chain) { continue; }
			MixerView* mixerView = gui->mixerView();
			if (mixerView == nullptr) { return; }
			gui->mainWindow()->showWindow(mixerView);
			mixerView->setCurrentMixerChannel(i);
			if (MixerChannelView* channelView = mixerView->channelView(i))
			{
				if (EffectRackView* rack = channelView->effectRackView())
				{
					rack->highlightEffect(const_cast<Effect*>(effect));
				}
			}
			return;
		}
	}

	// Track effects: open the track's window and show its Effects tab/rack.
	if (Song* song = Engine::getSong())
	{
		for (Track* track : song->tracks())
		{
			AudioBusHandle* bus = nullptr;
			if (auto* instrumentTrack = dynamic_cast<InstrumentTrack*>(track))
			{
				bus = instrumentTrack->audioBusHandle();
			}
			else if (auto* sampleTrack = dynamic_cast<SampleTrack*>(track))
			{
				bus = sampleTrack->audioBusHandle();
			}
			if (bus == nullptr || bus->effects() != chain) { continue; }

			SongEditorWindow* songEditor = gui->songEditor();
			if (songEditor == nullptr || songEditor->m_editor == nullptr) { return; }
			for (TrackView* trackView : songEditor->m_editor->trackViews())
			{
				if (trackView == nullptr || trackView->getTrack() != track) { continue; }
				if (auto* itv = dynamic_cast<InstrumentTrackView*>(trackView))
				{
					InstrumentTrackWindow* window = itv->getInstrumentTrackWindow();
					if (window == nullptr) { return; }
					window->toggleVisibility(true);
					if (window->tabWidgetParent() != nullptr)
					{
						window->tabWidgetParent()->setActiveTab(3);
					}
					if (EffectRackView* rack = window->effectRackView())
					{
						rack->highlightEffect(const_cast<Effect*>(effect));
					}
					return;
				}
				if (auto* stv = dynamic_cast<SampleTrackView*>(trackView))
				{
					SampleTrackWindow* window = stv->getSampleTrackWindow();
					if (window == nullptr) { return; }
					window->toggleVisibility(true);
					if (EffectRackView* rack = window->effectRackView())
					{
						rack->highlightEffect(const_cast<Effect*>(effect));
					}
					return;
				}
			}
		}
	}
}

void EffectControlDialog::contextMenuEvent(QContextMenuEvent* event)
{
	QMenu menu(this);
	const Effect* effect = m_effectControls != nullptr ? m_effectControls->effect() : nullptr;
	const QString effectName = effect != nullptr ? effect->displayName() : QString();
	const QString owner = ownerDescription();
	auto* info = menu.addAction(owner.isEmpty()
		? tr("Effect: %1").arg(effectName)
		: tr("Effect: %1 — %2").arg(effectName, owner));
	info->setEnabled(false);
	menu.addSeparator();
	auto* jumpAction = menu.addAction(tr("Jump to effect rack"));
	connect(jumpAction, &QAction::triggered, this, [this]() { jumpToRack(); });
	menu.exec(event->globalPos());
	event->accept();
}

} // namespace lmms::gui

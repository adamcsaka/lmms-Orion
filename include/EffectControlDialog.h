/*
 * EffectControlDialog.h - base-class for effect-dialogs for displaying and
 *                         editing control port values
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
 * License along with this program (see COPYING); if not, write to the
 * Free Software Foundation, Inc., 51 Franklin Street, Fifth Floor,
 * Boston, MA 02110-1301 USA.
 *
 */

#ifndef LMMS_GUI_EFFECT_CONTROL_DIALOG_H
#define LMMS_GUI_EFFECT_CONTROL_DIALOG_H

#include <QWidget>

#include "ModelView.h"

namespace lmms
{

class EffectControls;

namespace gui
{

class LMMS_EXPORT EffectControlDialog : public QWidget, public ModelView
{
public:
	EffectControlDialog(EffectControls* controls);
	~EffectControlDialog() override = default;

	//! Raises the effect rack that owns this effect (mixer channel or track)
	//! and highlights this effect in it.
	void jumpToRack();

protected:
	void showEvent(QShowEvent* event) override;
	void hideEvent(QHideEvent* event) override;
	void contextMenuEvent(QContextMenuEvent* event) override;

	EffectControls* m_effectControls;

private:
	//! Human-readable description of the track/mixer channel owning this effect.
	QString ownerDescription() const;
	//! Refreshes the window title with the owning track/mixer channel.
	void updateWindowTitle();
};

} // namespace gui

} // namespace lmms

#endif // LMMS_GUI_EFFECT_CONTROL_DIALOG_H

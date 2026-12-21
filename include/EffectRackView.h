/*
 * EffectRackView.h - view for effectChain-model
 *
 * Copyright (c) 2006-2007 Danny McRae <khjklujn@netscape.net>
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

#ifndef LMMS_GUI_EFFECT_RACK_VIEW_H
#define LMMS_GUI_EFFECT_RACK_VIEW_H

#include <QWidget>

#include "EffectChain.h"
#include "ModelView.h"
#include "Plugin.h"

class QScrollArea;

namespace lmms::gui
{

class EffectView;
class GroupBox;


class EffectRackView : public QWidget, public ModelView
{
	Q_OBJECT
public:
	EffectRackView( EffectChain* model, QWidget* parent = nullptr );
	~EffectRackView() override;

	static constexpr int DEFAULT_WIDTH = 245;

public slots:
	void clearViews();
	void moveUp(EffectView* view);
	void moveDown(EffectView* view);
	void deletePlugin(EffectView* view);
	void pasteEffect();
	void saveEffectChain();
	void loadEffectChain();
	void randomizeEffects();

	// Inserts the named plugin into the chain, updates the view and opens its
	// control dialog. Returns the created effect or nullptr on failure.
	Effect* addEffectByName(const QString& pluginName);
	// Same as addEffectByName, but instantiates the effect with the given
	// sub-plugin key name and attributes (e.g. for mixer channel FX slots).
	Effect* addEffectWithKey(const QString& pluginName, const QString& keyName,
		const Plugin::Descriptor::SubPluginFeatures::Key::AttributeMap& attributes);
	// Opens (or toggles) the control dialog of the view belonging to the given effect.
	void editEffectControls(Effect* effect);
	// Scrolls the rack to the given effect and briefly highlights it.
	void highlightEffect(Effect* effect);
	// Returns the first effect in the chain whose plugin name matches, or nullptr.
	Effect* findEffectByPluginName(const QString& pluginName) const;

private slots:
	virtual void update();
	void addEffect();


protected:
	void keyPressEvent( QKeyEvent* event ) override;
	void contextMenuEvent( QContextMenuEvent* event ) override;

private:
	void modelChanged() override;
	QSize sizeHint() const override;
	QSize minimumSizeHint() const override { return sizeHint(); }

	inline EffectChain* fxChain()
	{
		return castModel<EffectChain>();
	}

	inline const EffectChain* fxChain() const
	{
		return castModel<EffectChain>();
	}


	QVector<EffectView *> m_effectViews;

	GroupBox* m_effectsGroupBox;
	QScrollArea* m_scrollArea;

	int m_lastY;

} ;

} // namespace lmms::gui

#endif // LMMS_GUI_EFFECT_RACK_VIEW_H

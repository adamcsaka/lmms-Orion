/*
 * ControlShortcutDialog.h - editor for per-control keyboard shortcuts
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
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public
 * License along with this program (see COPYING); if not, write to the
 * Free Software Foundation, Inc., 51 Franklin Street, Fifth Floor,
 * Boston, MA 02110-1301 USA.
 *
 */

#ifndef LMMS_GUI_CONTROL_SHORTCUT_DIALOG_H
#define LMMS_GUI_CONTROL_SHORTCUT_DIALOG_H

#include <QDialog>
#include <QPointer>
#include <QVector>

#include "ControlShortcuts.h"
#include "lmms_export.h"

class QComboBox;
class QDoubleSpinBox;
class QGroupBox;
class QKeySequenceEdit;
class QSpinBox;
class QVBoxLayout;
class QWidget;

namespace lmms::gui
{

class LMMS_EXPORT ControlShortcutDialog : public QDialog
{
	Q_OBJECT
public:
	//! Edit the shortcut of a live control widget (context-menu entry point)
	explicit ControlShortcutDialog( QWidget* target, QWidget* parent = nullptr );
	//! Edit the shortcut of a stored target id (settings list entry point)
	explicit ControlShortcutDialog( const QString& targetId, QWidget* parent = nullptr );

	QString targetId() const { return m_targetId; }

private slots:
	void onStepsChanged( int count );
	void onFillEvenly();
	void onRemove();

private:
	void init( const QString& targetId, const QString& label,
		float minValue, float maxValue, const ControlShortcuts::Binding* existing,
		bool activatesWidget );
	void rebuildValueRows();
	void accept() override;

	QString m_targetId;
	QString m_label;
	float m_minValue = 0.0f;
	float m_maxValue = 0.0f;
	bool m_hadExisting = false;
	//! The target has no model: the shortcut presses the button instead of
	//! cycling through step values.
	bool m_activatesWidget = false;
	//! Live control when the dialog was opened from the widget itself.
	//! Saving goes through setBinding() so the target registry is
	//! refreshed under the widget's current path id.
	QPointer<QWidget> m_targetWidget;

	QKeySequenceEdit* m_keyEdit = nullptr;
	QSpinBox* m_stepsSpin = nullptr;
	QComboBox* m_modeCombo = nullptr;
	QGroupBox* m_stepsContainer = nullptr;
	QVBoxLayout* m_stepsLayout = nullptr;
	QVector<QDoubleSpinBox*> m_valueSpins;
};

} // namespace lmms::gui

#endif // LMMS_GUI_CONTROL_SHORTCUT_DIALOG_H

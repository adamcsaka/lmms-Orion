/*
 * ShortcutsDialog.h - unified keyboard shortcut manager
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

#ifndef LMMS_GUI_SHORTCUTS_DIALOG_H
#define LMMS_GUI_SHORTCUTS_DIALOG_H

#include <QDialog>

#include "lmms_export.h"

class QCheckBox;
class QLineEdit;
class QTreeWidget;
class QTreeWidgetItem;

namespace lmms::gui
{

//! One window for every keyboard shortcut in the application:
//!  - "Control shortcuts": multi-step value shortcuts bound to
//!    individual knobs, faders, sliders, spinboxes and buttons
//!  - "Application shortcuts": the built-in QAction/QShortcut keys
//!    (window switching, editing commands, ...) which can be re-bound
//!    or disabled.
class LMMS_EXPORT ShortcutsDialog : public QDialog
{
	Q_OBJECT
public:
	explicit ShortcutsDialog( QWidget* parent = nullptr );

	//! True when the user asked to open the Control Surface from this dialog.
	bool controlSurfaceRequested() const { return m_controlSurfaceRequested; }

private slots:
	void onControlItemActivated( QTreeWidgetItem* item, int column );
	void onAppItemActivated( QTreeWidgetItem* item, int column );
	void onRemoveControlShortcut();
	void onResetAppShortcut();
	void onResetAllAppShortcuts();
	void onFilterChanged( const QString& text );

protected:
	void showEvent( QShowEvent* event ) override;

private:
	void rebuildControlList();
	void rebuildAppList();
	void editControlTarget( const QString& targetId );
	void editAppEntry( const QString& entryId );
	void applyFilter();

	QLineEdit* m_filterEdit = nullptr;
	QTreeWidget* m_controlTree = nullptr;
	QTreeWidget* m_appTree = nullptr;
	QCheckBox* m_hideUnboundCheck = nullptr;
	QCheckBox* m_onlyChangedCheck = nullptr;
	bool m_controlSurfaceRequested = false;
};

} // namespace lmms::gui

#endif // LMMS_GUI_SHORTCUTS_DIALOG_H

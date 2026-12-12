/*
 * AppShortcuts.h - re-bindable application shortcuts (QAction / QShortcut)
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

#ifndef LMMS_GUI_APP_SHORTCUTS_H
#define LMMS_GUI_APP_SHORTCUTS_H

#include <QHash>
#include <QList>
#include <QObject>
#include <QSet>
#include <QString>

#include <optional>

#include "lmms_export.h"

class QAbstractButton;
class QAction;
class QKeySequence;
class QShortcut;
class QWidget;

namespace lmms::gui
{

//! Central registry for the application's built-in shortcuts.
//!
//! LMMS assigns shortcuts in many places (QAction::setShortcut,
//! QShortcut constructors, editor actions). This manager scans every
//! top-level widget for shortcut-bearing objects, lets the user
//! override their key sequences, and re-applies the overrides whenever
//! a window is shown - including windows created lazily after startup.
//!
//! Overrides persist in lmms.conf (appshortcuts/overrides) as
//! "id \t defaultKey \t overrideKey" lines. An empty overrideKey means
//! "use the built-in default"; the literal string "None" disables the
//! shortcut entirely.
class LMMS_EXPORT AppShortcuts : public QObject
{
	Q_OBJECT
public:
	struct Entry
	{
		QString id;           //!< stable identifier (widget path + action name)
		QString title;        //!< display text of the action / shortcut owner
		QString owner;        //!< top-level window the shortcut belongs to
		QString kind;         //!< "action" or "shortcut"
		QString defaultKey;   //!< built-in key sequence string
		QString overrideKey;  //!< "" = default, "None" = disabled, else key
		QString effectiveKey; //!< what is currently active
		QAction* action = nullptr;
		QShortcut* shortcutObj = nullptr;
		QAbstractButton* button = nullptr;
	};

	//! Sentinel override value that disables a shortcut
	static const QString kDisabled;

	//! An existing binding that blocks a key sequence.
	struct ShortcutConflict
	{
		QString id;          //!< target id of the conflicting binding
		QString description; //!< human readable name for the UI
		bool controlShortcut = false; //!< false = application shortcut
	};

	static AppShortcuts* instance();

	//! Scans all top-level widgets for shortcut-bearing objects.
	//! Also applies pending overrides to everything found.
	QList<Entry> scan();

	//! Returns the entry with the given id, or an invalid Entry.
	Entry entryFor( const QString& id ) const;

	//! Sets (or clears, when key is empty) the override for id and
	//! applies it immediately. Returns false for unknown ids.
	bool setOverride( const QString& id, const QString& keySequence );

	//! Drops every override and restores the built-in defaults.
	void resetAllOverrides();

	//! True when the key sequence is already used by an application
	//! shortcut (or another entry), excluding the entry `exceptId`.
	bool isKeyUsed( const QString& keySequence, const QString& exceptId = QString() ) const;

	//! Human readable conflict description for isKeyUsed()==true.
	QString keyConflictDescription( const QString& keySequence,
		const QString& exceptId = QString() ) const;

	//! Finds the binding that blocks \a keySequence (ignoring \a exceptId).
	std::optional<ShortcutConflict> findShortcutConflict( const QString& keySequence,
		const QString& exceptId = QString() ) const;

	//! Removes (control shortcut) or disables (application shortcut) the
	//! conflicting binding so the key can be assigned.
	bool resolveShortcutConflict( const ShortcutConflict& conflict );

protected:
	bool eventFilter( QObject* watched, QEvent* event ) override;

private:
	explicit AppShortcuts( QObject* parent = nullptr );

	void loadOverrides();
	void saveOverrides() const;
	void applyTo( QWidget* root );
	Entry makeEntry( QAction* action, QSet<QString>& usedIds ) const;
	Entry makeEntry( QShortcut* shortcut, QSet<QString>& usedIds ) const;
	Entry makeEntry( QAbstractButton* button, QSet<QString>& usedIds ) const;
	void applyEntry( const Entry& e ) const;
	QString recordKey( const QString& id ) const;
	//! Label of a conflicting per-control shortcut, if that's the clash.
	QString keyConflictLabel( const QString& keySequence,
		const QString& exceptId ) const;

	//! id -> (defaultKey, overrideKey)
	QHash<QString, QPair<QString, QString>> m_records;
};

//! Convenience accessor
inline AppShortcuts* appShortcuts() { return AppShortcuts::instance(); }

} // namespace lmms::gui

#endif // LMMS_GUI_APP_SHORTCUTS_H

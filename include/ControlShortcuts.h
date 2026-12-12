/*
 * ControlShortcuts.h - per-control keyboard shortcuts with multi-step values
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

#ifndef LMMS_GUI_CONTROL_SHORTCUTS_H
#define LMMS_GUI_CONTROL_SHORTCUTS_H

#include <QHash>
#include <QList>
#include <QObject>
#include <QPointer>
#include <QVector>

#include "lmms_export.h"

class QShortcut;
class QWidget;

namespace lmms { class AutomatableModel; }

namespace lmms::gui
{

class LMMS_EXPORT ControlShortcuts : public QObject
{
	Q_OBJECT
public:
	enum class StepMode
	{
		Sequential = 0, //!< advance through the values in order, wrap around
		Random    = 1, //!< pick a random value from the list on each press
		Reverse   = 2, //!< advance through the values in reverse order, wrap around
	};

	struct Binding
	{
		QString keySequence;          //!< QKeySequence string, empty = unbound
		QVector<float> values;        //!< step values applied on each key press
		StepMode mode = StepMode::Sequential;
		QString label;                //!< human readable control name (for the settings list)
		float minValue = 0.0f;
		float maxValue = 0.0f;
		int position = 0;             //!< runtime cursor for sequential/reverse modes
		//! The target has no model: the shortcut activates (clicks) the widget.
		bool activatesWidget = false;
	};

	static ControlShortcuts* instance();

	//! Builds a stable-as-possible identifier for a shortcut-capable widget
	//! from its widget hierarchy (class names + sibling indices).
	QString targetIdFor( QWidget* w ) const;

	//! Registers a widget so shortcuts can find it when their key is pressed.
	//! Safe to call for every editor; the id is computed once.
	void registerTarget( QWidget* w );

	//! Resolves the AutomatableModel behind a shortcut-capable widget
	//! (any AutomatableModelView: knob/fader/slider/spinbox/button),
	//! nullptr for unsupported widgets.
	AutomatableModel* modelFor( QWidget* w ) const;

	//! True for widgets that can be driven without a model, i.e. plain
	//! buttons: the assigned shortcut clicks them.
	static bool isActivatable( QWidget* w );

	struct TargetInfo
	{
		QString id;
		QString label;
		QWidget* widget;
	};

	//! All live registered targets that resolve to an AutomatableModel.
	QList<TargetInfo> registeredTargets() const;
	//! Live widget for a stored target id (nullptr if gone). Falls back to
	//! scanning the live widget tree, so it also resolves ids saved by
	//! older versions (whose sibling indices were all -1) and ids whose
	//! widget hierarchy changed since the binding was created.
	QWidget* widgetForId( const QString& id ) const;

	bool bindingFor( QWidget* w, Binding* out = nullptr ) const;
	bool bindingForId( const QString& id, Binding* out = nullptr ) const;

	//! Creates or replaces the binding for the widget's target id.
	//! Returns false when the key conflicts with another control shortcut.
	bool setBinding( QWidget* w, const QString& keySequence,
		const QVector<float>& values, StepMode mode );
	//! Same as setBinding but addressed by stored target id (settings UI).
	//! With \a activatesWidget the binding may have no step values: the
	//! shortcut simply clicks the target.
	bool setBindingForId( const QString& id, const QString& label,
		float minValue, float maxValue, const QString& keySequence,
		const QVector<float>& values, StepMode mode,
		bool activatesWidget = false );

	void removeBinding( QWidget* w );
	void removeBindingForId( const QString& id );

	QList<QPair<QString, Binding>> allBindings() const;

	//! Serialized form stored in the project file (empty when no bindings).
	QString serializeAll() const;
	//! Replaces the whole binding set with the project's stored data. When
	//! the project predates project-scoped control shortcuts, the bindings
	//! migrated from lmms.conf are adopted once instead of being dropped.
	void loadProjectData( const QString& data );
	//! Starts a fresh binding set for a new project (adopts a pending
	//! legacy migration once).
	void newProjectData();

protected:
	bool eventFilter( QObject* watched, QEvent* event ) override;

private slots:
	void triggerId( const QString& id );

private:
	explicit ControlShortcuts( QObject* parent = nullptr );
	void rebuildShortcut( const QString& id );
	void loadLegacyBindings();
	//! Marks the owning project modified after a binding edit; the data
	//! itself is serialized from the live bindings on project save.
	void saveBindings() const;
	void clearAll();
	//! Marks the current project modified after a binding edit; the data
	//! itself is serialized from the live bindings when the project saves.
	void syncToProject();
	QString serialize( const Binding& b ) const;
	bool deserialize( const QString& line, QString* id, Binding* b ) const;

	//! Resolves a stored target id to a live control. Resolution order:
	//! registry hit, exact live path, then an index-insensitive path
	//! match (legacy v15.4.0 ids / reparented widgets) preferring the
	//! widget whose model name matches the stored binding label.
	QWidget* resolveTarget( const QString& id, const Binding* binding ) const;
	//! Removes a binding and its QShortcut (no config write).
	void eraseBinding( const QString& id );

	QHash<QString, QPointer<QWidget>> m_targets;   //!< targetId -> live widget
	QHash<QWidget*, QString> m_widgetIds;          //!< widget -> last registered id
	QHash<QString, Binding> m_bindings;            //!< targetId -> binding
	QHash<QString, QShortcut*> m_shortcuts;        //!< targetId -> active QShortcut
	QString m_legacyData;                          //!< lmms.conf bindings awaiting first project
	bool m_legacyPending = false;                  //!< true until migrated or cleared
};

//! Convenience accessor
inline ControlShortcuts* controlShortcuts() { return ControlShortcuts::instance(); }

} // namespace lmms::gui

#endif // LMMS_GUI_CONTROL_SHORTCUTS_H

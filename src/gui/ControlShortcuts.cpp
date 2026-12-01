/*
 * ControlShortcuts.cpp - per-control keyboard shortcuts with multi-step values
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

#include "ControlShortcuts.h"

#include <QApplication>
#include <QEvent>
#include <QKeySequence>
#include <QRegularExpression>
#include <QShortcut>
#include <QVariant>
#include <QWidget>

#include <algorithm>
#include <cstdlib>

#include "AppShortcuts.h"
#include "AutomatableModel.h"
#include "AutomatableModelView.h"
#include "ConfigManager.h"
#include "Engine.h"
#include "ProjectJournal.h"
#include "Song.h"


namespace lmms::gui
{

namespace
{

//! Strips the "[n]" sibling-index markers from a path id. v15.4.0 saved
//! every unnamed sibling of a class under the same "[...]" marker (the
//! index computation matched objectName against a class name and always
//! produced -1), so old bindings have to be matched with the indices
//! removed.
QString withoutIndices( const QString& id )
{
	static const QRegularExpression re( QStringLiteral( "\\[[^\\]]*\\]" ) );
	QString out = id;
	out.remove( re );
	return out;
}

} // namespace


ControlShortcuts* ControlShortcuts::instance()
{
	static ControlShortcuts inst;
	return &inst;
}


ControlShortcuts::ControlShortcuts( QObject* parent ) :
	QObject( parent )
{
	loadLegacyBindings();
	// Re-register controls whenever they are reparented or shown, so their
	// id always reflects the final widget hierarchy. Widgets are often
	// created with a temporary parent and only later placed in their real
	// container, which used to leave the registry pointing at a stale id.
	if( qApp != nullptr )
	{
		qApp->installEventFilter( this );
	}
}


QString ControlShortcuts::targetIdFor( QWidget* w ) const
{
	QStringList parts;
	for( QWidget* cur = w; cur != nullptr; cur = cur->parentWidget() )
	{
		QString name = cur->objectName();
		if( name.isEmpty() )
		{
			name = QString::fromLatin1( cur->metaObject()->className() );
			if( QWidget* p = cur->parentWidget() )
			{
				// disambiguate same-class siblings by their real index.
				// NB: findChildren<T>(name) matches objectName, not the
				// class name, so pass an empty name and compare classes.
				int idx = 0;
				const auto children = p->findChildren<QWidget*>(
					QString(), Qt::FindDirectChildrenOnly );
				for( QWidget* sibling : children )
				{
					if( sibling == cur ) { break; }
					if( sibling->metaObject()->className()
						== cur->metaObject()->className() )
					{
						++idx;
					}
				}
				name += QStringLiteral( "[%1]" ).arg( idx );
			}
		}
		parts.prepend( name );
	}
	return parts.join( QLatin1Char( '/' ) );
}


void ControlShortcuts::registerTarget( QWidget* w )
{
	if( w == nullptr ) { return; }
	const QString id = targetIdFor( w );
	// drop stale ids that still point at this widget so re-registration
	// after a hierarchy change does not leave duplicates behind
	for( auto it = m_targets.begin(); it != m_targets.end(); )
	{
		if( it.key() != id && it.value() == w )
		{
			it = m_targets.erase( it );
		}
		else
		{
			++it;
		}
	}
	m_targets.insert( id, QPointer<QWidget>( w ) );
}


AutomatableModel* ControlShortcuts::modelFor( QWidget* w ) const
{
	if( w == nullptr ) { return nullptr; }
	// Every shortcut-capable control (knob, fader, slider, spinbox,
	// button, button group) derives from AutomatableModelView, so a
	// single dynamic_cast covers them all - including widgets that do
	// not have their own context-menu entry.
	if( auto* amv = dynamic_cast<AutomatableModelView*>( w ) )
	{
		return amv->modelUntyped();
	}
	return nullptr;
}


QList<ControlShortcuts::TargetInfo> ControlShortcuts::registeredTargets() const
{
	QList<TargetInfo> out;
	for( auto it = m_targets.constBegin(); it != m_targets.constEnd(); ++it )
	{
		QWidget* w = it.value();
		if( w == nullptr ) { continue; }
		AutomatableModel* model = modelFor( w );
		if( model == nullptr ) { continue; }
		QString label = model->displayName();
		if( label.isEmpty() ) { label = it.key(); }
		out.append( { it.key(), label, w } );
	}
	return out;
}


QWidget* ControlShortcuts::resolveTarget( const QString& id,
	const Binding* binding ) const
{
	if( id.isEmpty() ) { return nullptr; }

	// 1. registry hit (fast path)
	auto it = m_targets.constFind( id );
	if( it != m_targets.constEnd() && it.value() != nullptr )
	{
		return it.value();
	}

	// 2. exact path against the live widget tree. The registry entry may
	//    be stale, overwritten by an id collision or created before the
	//    widget was reparented - the widget itself is still there.
	for( QWidget* w : QApplication::allWidgets() )
	{
		if( modelFor( w ) != nullptr && targetIdFor( w ) == id )
		{
			return w;
		}
	}

	// 3. index-insensitive match for legacy ids and controls that moved
	//    to another container/window since the binding was created.
	const QString loose = withoutIndices( id );
	const QString label = binding != nullptr ? binding->label : QString();
	QList<QWidget*> candidates;
	QWidget* labelMatch = nullptr;
	QWidget* activeWindowMatch = nullptr;
	QWidget* activeWindow = QApplication::activeWindow();
	for( QWidget* w : QApplication::allWidgets() )
	{
		AutomatableModel* model = modelFor( w );
		if( model == nullptr ) { continue; }
		if( withoutIndices( targetIdFor( w ) ) != loose ) { continue; }
		candidates.append( w );
		if( labelMatch == nullptr && !label.isEmpty()
			&& model->displayName() == label )
		{
			labelMatch = w;
		}
		if( activeWindowMatch == nullptr && activeWindow != nullptr
			&& w->window() == activeWindow )
		{
			activeWindowMatch = w;
		}
	}

	if( labelMatch != nullptr ) { return labelMatch; }
	if( candidates.size() == 1 ) { return candidates.first(); }

	// ambiguous path: only trust it when exactly one candidate is visible
	// or lives in the active window
	QList<QWidget*> visible;
	for( QWidget* w : candidates )
	{
		if( w->isVisible() ) { visible.append( w ); }
	}
	if( visible.size() == 1 ) { return visible.first(); }
	if( activeWindowMatch != nullptr
		&& visible.contains( activeWindowMatch ) )
	{
		return activeWindowMatch;
	}
	return nullptr;
}


QWidget* ControlShortcuts::widgetForId( const QString& id ) const
{
	Binding b;
	const Binding* bp = bindingForId( id, &b ) ? &b : nullptr;
	return resolveTarget( id, bp );
}


bool ControlShortcuts::bindingFor( QWidget* w, Binding* out ) const
{
	if( w == nullptr ) { return false; }
	if( bindingForId( targetIdFor( w ), out ) ) { return true; }

	// a legacy/stale id may still be the one this widget is bound under
	for( auto it = m_bindings.constBegin(); it != m_bindings.constEnd(); ++it )
	{
		if( resolveTarget( it.key(), &it.value() ) == w )
		{
			if( out != nullptr ) { *out = it.value(); }
			return true;
		}
	}
	return false;
}


bool ControlShortcuts::bindingForId( const QString& id, Binding* out ) const
{
	auto it = m_bindings.constFind( id );
	if( it == m_bindings.constEnd() ) { return false; }
	if( out != nullptr ) { *out = it.value(); }
	return true;
}


bool ControlShortcuts::setBinding( QWidget* w, const QString& keySequence,
	const QVector<float>& values, StepMode mode )
{
	if( w == nullptr ) { return false; }

	// refresh the target registry under the CURRENT path id - the id
	// computed at construction time may have drifted as the widget
	// hierarchy changed, which would orphan the binding
	registerTarget( w );

	AutomatableModel* model = modelFor( w );
	const QString label = model != nullptr && !model->displayName().isEmpty()
		? model->displayName()
		: ( w->windowTitle().isEmpty() ? w->metaObject()->className() : w->windowTitle() );

	const QString id = targetIdFor( w );

	// Drop any binding that already points at this same widget under a
	// stale id (legacy v15.4.0 save, reparented control). Otherwise the
	// new binding would be rejected as a duplicate of its own old entry.
	QStringList stale;
	for( auto it = m_bindings.constBegin(); it != m_bindings.constEnd(); ++it )
	{
		if( it.key() != id && resolveTarget( it.key(), &it.value() ) == w )
		{
			stale.append( it.key() );
		}
	}
	for( const QString& oldId : stale )
	{
		eraseBinding( oldId );
	}

	return setBindingForId( id, label,
		model != nullptr ? model->minValue<float>() : 0.0f,
		model != nullptr ? model->maxValue<float>() : 0.0f,
		keySequence, values, mode );
}


bool ControlShortcuts::setBindingForId( const QString& id, const QString& label,
	float minValue, float maxValue, const QString& keySequence,
	const QVector<float>& values, StepMode mode )
{
	Binding b;
	b.keySequence = keySequence;
	b.values = values;
	b.mode = mode;
	b.label = label;
	b.minValue = minValue;
	b.maxValue = maxValue;
	b.position = 0;

	// refuse empty bindings, keys already used by another control
	// shortcut, and keys already used by an application shortcut
	// (Qt treats those as ambiguous and NEITHER would fire).
	if( keySequence.isEmpty() || values.isEmpty() ) { return false; }
	const QKeySequence ks( keySequence );
	if( ks.isEmpty() ) { return false; }
	for( auto it = m_bindings.constBegin(); it != m_bindings.constEnd(); ++it )
	{
		if( it.key() != id && it.value().keySequence == keySequence )
		{
			return false;
		}
	}
	if( appShortcuts()->isKeyUsed( keySequence, id ) )
	{
		return false;
	}

	m_bindings.insert( id, b );
	rebuildShortcut( id );
	saveBindings();
	return true;
}


void ControlShortcuts::eraseBinding( const QString& id )
{
	m_bindings.remove( id );
	if( auto* sc = m_shortcuts.take( id ) )
	{
		sc->deleteLater();
	}
}


void ControlShortcuts::removeBinding( QWidget* w )
{
	if( w != nullptr ) { removeBindingForId( targetIdFor( w ) ); }
}


void ControlShortcuts::removeBindingForId( const QString& id )
{
	// the binding may be stored under a stale id that still resolves to
	// this widget, so remove every entry that points at the same control
	QWidget* w = widgetForId( id );
	eraseBinding( id );
	if( w != nullptr )
	{
		QStringList stale;
		for( auto it = m_bindings.constBegin(); it != m_bindings.constEnd(); ++it )
		{
			if( it.key() != id && resolveTarget( it.key(), &it.value() ) == w )
			{
				stale.append( it.key() );
			}
		}
		for( const QString& oldId : stale )
		{
			eraseBinding( oldId );
		}
	}
	saveBindings();
}


QList<QPair<QString, ControlShortcuts::Binding>> ControlShortcuts::allBindings() const
{
	QList<QPair<QString, Binding>> out;
	for( auto it = m_bindings.constBegin(); it != m_bindings.constEnd(); ++it )
	{
		out.append( { it.key(), it.value() } );
	}
	return out;
}


void ControlShortcuts::rebuildShortcut( const QString& id )
{
	if( auto* old = m_shortcuts.take( id ) )
	{
		old->deleteLater();
	}

	auto it = m_bindings.constFind( id );
	if( it == m_bindings.constEnd() || it->keySequence.isEmpty() ) { return; }
	// can't create shortcuts before the application object exists
	if( QCoreApplication::instance() == nullptr ) { return; }

	const QKeySequence keySeq( it->keySequence );
	auto* sc = new QShortcut( keySeq, QCoreApplication::instance() );
	sc->setContext( Qt::ApplicationShortcut );
	// mark as a control-value shortcut so the application-shortcut
	// scanner does not list or re-bind it
	sc->setProperty( "lmms.controlShortcut", true );
	connect( sc, &QShortcut::activated, this, [this, id]() { triggerId( id ); } );
	m_shortcuts.insert( id, sc );
}


void ControlShortcuts::triggerId( const QString& id )
{
	auto bit = m_bindings.find( id );
	if( bit == m_bindings.end() || bit->values.isEmpty() ) { return; }

	Binding binding = *bit;
	QWidget* target = resolveTarget( id, &binding );
	if( target == nullptr ) { return; }

	// re-register under the live path
	registerTarget( target );

	// self-heal legacy/stale ids: move the binding to the current id so
	// persistence and the shortcut list stay in sync
	const QString liveId = targetIdFor( target );
	if( liveId != id && !m_bindings.contains( liveId ) )
	{
		m_bindings.erase( bit );
		m_bindings.insert( liveId, binding );
		if( auto* old = m_shortcuts.take( id ) )
		{
			old->deleteLater();
		}
		rebuildShortcut( liveId );
		saveBindings();
		bit = m_bindings.find( liveId );
		if( bit == m_bindings.end() ) { return; }
	}

	AutomatableModel* model = modelFor( target );
	if( model == nullptr ) { return; }

	Binding& b = *bit;
	int idx = 0;
	switch( b.mode )
	{
		case StepMode::Random:
			idx = std::rand() % b.values.size();
			break;
		case StepMode::Reverse:
			idx = b.values.size() - 1 - ( b.position % b.values.size() );
			++b.position;
			break;
		case StepMode::Sequential:
		default:
			idx = b.position % b.values.size();
			++b.position;
			break;
	}

	const float v = std::clamp( b.values[idx], b.minValue, b.maxValue );
	model->addJournalCheckPoint();
	model->setValue( v );
}


bool ControlShortcuts::eventFilter( QObject* watched, QEvent* event )
{
	const auto type = event->type();
	if( type == QEvent::Show || type == QEvent::ParentChange )
	{
		if( auto* w = qobject_cast<QWidget*>( watched ) )
		{
			if( dynamic_cast<AutomatableModelView*>( w ) != nullptr )
			{
				registerTarget( w );
			}
		}
	}
	return QObject::eventFilter( watched, event );
}


// ------------------------------------------------------------------
// persistence: one ConfigManager entry holding all bindings
// ------------------------------------------------------------------

QString ControlShortcuts::serialize( const Binding& b ) const
{
	QStringList vals;
	for( float v : b.values ) { vals << QString::number( v, 'g', 8 ); }
	return QStringLiteral( "%1\t%2\t%3\t%4\t%5" )
		.arg( b.keySequence, QString::number( static_cast<int>( b.mode ) ),
			vals.join( ',' ), b.label, QString::number( b.minValue ) + ',' + QString::number( b.maxValue ) );
}


bool ControlShortcuts::deserialize( const QString& line, QString* id, Binding* b ) const
{
	const QStringList f = line.split( '\t' );
	if( f.size() < 6 ) { return false; }
	*id = f[0];
	b->keySequence = f[1];
	b->mode = static_cast<StepMode>( qBound( 0, f[2].toInt(), 2 ) );
	b->values.clear();
	for( const QString& s : f[3].split( ',', Qt::SkipEmptyParts ) )
	{
		b->values << s.toFloat();
	}
	b->label = f[4];
	const QStringList mm = f[5].split( ',' );
	if( mm.size() == 2 )
	{
		b->minValue = mm[0].toFloat();
		b->maxValue = mm[1].toFloat();
	}
	return !b->values.isEmpty();
}


void ControlShortcuts::loadLegacyBindings()
{
	const QString data = ConfigManager::inst()->value( "ctrlshortcuts", "bindings" );
	if( data.isEmpty() ) { return; }
	m_legacyData = data;
	m_legacyPending = true;
}

void ControlShortcuts::clearAll()
{
	for( auto* sc : m_shortcuts )
	{
		sc->deleteLater();
	}
	m_shortcuts.clear();
	m_bindings.clear();
}

QString ControlShortcuts::serializeAll() const
{
	QStringList lines;
	for( auto it = m_bindings.constBegin(); it != m_bindings.constEnd(); ++it )
	{
		lines << it.key() + QLatin1Char( '\t' ) + serialize( it.value() );
	}
	return lines.join( '\n' );
}

void ControlShortcuts::loadProjectData( const QString& data )
{
	clearAll();

	if( !data.isEmpty() )
	{
		for( const QString& line : data.split( '\n', Qt::SkipEmptyParts ) )
		{
			QString id;
			Binding b;
			if( deserialize( line, &id, &b ) )
			{
				m_bindings.insert( id, b );
				rebuildShortcut( id );
			}
		}
	}
	else if( m_legacyPending && !m_legacyData.isEmpty() )
	{
		// First project without stored data: adopt the legacy global
		// bindings once, then drop the global key so they are not
		// re-migrated into every future project.
		for( const QString& line : m_legacyData.split( '\n', Qt::SkipEmptyParts ) )
		{
			QString id;
			Binding b;
			if( deserialize( line, &id, &b ) )
			{
				m_bindings.insert( id, b );
				rebuildShortcut( id );
			}
		}
		m_legacyPending = false;
		m_legacyData.clear();
		ConfigManager::inst()->deleteValue( "ctrlshortcuts", "bindings" );
		ConfigManager::inst()->saveConfigFile();
	}
}

void ControlShortcuts::newProjectData()
{
	clearAll();
	m_legacyPending = false;
	m_legacyData.clear();
}

void ControlShortcuts::syncToProject()
{
	if( Engine::getSong() != nullptr )
	{
		Engine::getSong()->setModified();
	}
}

void ControlShortcuts::loadBindings()
{
	// Kept for compatibility; project loading now uses loadProjectData().
	loadProjectData( ConfigManager::inst()->value( "ctrlshortcuts", "bindings" ) );
}

void ControlShortcuts::saveBindings() const
{
	// The live bindings are serialized into the project file by
	// Song::saveProjectFile(); this only marks the project modified.
	const_cast<ControlShortcuts*>( this )->syncToProject();
}


} // namespace lmms::gui

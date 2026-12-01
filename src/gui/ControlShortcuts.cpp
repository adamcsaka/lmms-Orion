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
#include <QKeySequence>
#include <QShortcut>
#include <QVariant>
#include <QWidget>

#include <algorithm>
#include <cstdlib>

#include "AppShortcuts.h"
#include "AutomatableModel.h"
#include "AutomatableModelView.h"
#include "ConfigManager.h"
#include "ProjectJournal.h"


namespace lmms::gui
{


ControlShortcuts* ControlShortcuts::instance()
{
	static ControlShortcuts inst;
	return &inst;
}


ControlShortcuts::ControlShortcuts( QObject* parent ) :
	QObject( parent )
{
	loadBindings();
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
				// disambiguate same-class siblings by their index
				int idx = 0;
				const auto children = p->findChildren<QWidget*>(
					QString::fromLatin1( cur->metaObject()->className() ),
					Qt::FindDirectChildrenOnly );
				idx = children.indexOf( cur );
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


QWidget* ControlShortcuts::widgetForId( const QString& id ) const
{
	auto it = m_targets.constFind( id );
	if( it != m_targets.constEnd() && it.value() != nullptr )
	{
		return it.value();
	}
	// fall back to re-resolving the path id against live widgets
	for( auto tit = m_targets.constBegin(); tit != m_targets.constEnd(); ++tit )
	{
		QWidget* w = tit.value();
		if( w != nullptr && targetIdFor( w ) == id ) { return w; }
	}
	return nullptr;
}


bool ControlShortcuts::bindingFor( QWidget* w, Binding* out ) const
{
	return w != nullptr && bindingForId( targetIdFor( w ), out );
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

	return setBindingForId( targetIdFor( w ), label,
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


void ControlShortcuts::removeBinding( QWidget* w )
{
	if( w != nullptr ) { removeBindingForId( targetIdFor( w ) ); }
}


void ControlShortcuts::removeBindingForId( const QString& id )
{
	m_bindings.remove( id );
	if( auto* sc = m_shortcuts.take( id ) )
	{
		sc->deleteLater();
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

	// resolve the widget: prefer the registry, but fall back to
	// re-scanning live targets because path-based ids drift as the
	// widget hierarchy changes
	QWidget* target = nullptr;
	auto tit = m_targets.constFind( id );
	if( tit != m_targets.constEnd() ) { target = tit.value(); }

	if( target == nullptr )
	{
		for( auto it = m_targets.constBegin(); it != m_targets.constEnd(); ++it )
		{
			QWidget* w = it.value();
			if( w != nullptr && targetIdFor( w ) == id )
			{
				target = w;
				break;
			}
		}
	}
	if( target == nullptr ) { return; }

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


void ControlShortcuts::loadBindings()
{
	const QString data = ConfigManager::inst()->value( "ctrlshortcuts", "bindings" );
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


void ControlShortcuts::saveBindings() const
{
	QStringList lines;
	for( auto it = m_bindings.constBegin(); it != m_bindings.constEnd(); ++it )
	{
		lines << it.key() + QLatin1Char( '\t' ) + serialize( it.value() );
	}
	ConfigManager::inst()->setValue( "ctrlshortcuts", "bindings", lines.join( '\n' ) );
	ConfigManager::inst()->saveConfigFile();
}


} // namespace lmms::gui

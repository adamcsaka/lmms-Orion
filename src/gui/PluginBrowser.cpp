/*
 * PluginBrowser.cpp - implementation of the plugin-browser
 *
 * Copyright (c) 2005-2009 Tobias Doerffel <tobydox/at/users.sourceforge.net>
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

#include "PluginBrowser.h"

#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QShowEvent>
#include <QStyleOption>
#include <QTreeWidget>

#include "embed.h"
#include "Engine.h"
#include "GuiApplication.h"
#include "InstrumentTrack.h"
#include "InstrumentTrackView.h"
#include "InstrumentTrackWindow.h"
#include "PatternEditor.h"
#include "PatternStore.h"
#include "Song.h"
#include "SongEditor.h"
#include "StringPairDrag.h"
#include "TrackContainerView.h"
#include "PluginFactory.h"

namespace lmms::gui
{


PluginBrowser::PluginBrowser( QWidget * _parent ) :
	SideBarWidget( tr( "Instrument Plugins" ),
				embed::getIconPixmap( "plugins" ).transformed( QTransform().rotate( 90 ) ), _parent )
{
	setWindowTitle( tr( "Instrument browser" ) );
	m_view = new QWidget( contentParent() );
	//m_view->setFrameShape( QFrame::NoFrame );

	addContentWidget( m_view );

	auto view_layout = new QVBoxLayout(m_view);
	view_layout->setContentsMargins(5, 5, 5, 5);
	view_layout->setSpacing( 5 );


	auto hint = new QLabel( tr( "Drag an instrument "
					"into either the Song Editor, the "
					"Pattern Editor or an "
					"existing instrument track." ),
								m_view );
	hint->setWordWrap( true );

	auto searchBar = new QLineEdit(m_view);
	searchBar->setPlaceholderText(tr("Search"));
	searchBar->setMaxLength(64);
	searchBar->setClearButtonEnabled(true);
	searchBar->addAction(embed::getIconPixmap("zoom"), QLineEdit::LeadingPosition);

	m_descTree = new QTreeWidget( m_view );
	m_descTree->setColumnCount( 1 );
	m_descTree->header()->setVisible( false );
	m_descTree->setIndentation( 10 );
	m_descTree->setSelectionMode( QAbstractItemView::NoSelection );

	connect( searchBar, SIGNAL( textEdited( const QString& ) ),
			this, SLOT( onFilterChanged( const QString& ) ) );

	view_layout->addWidget( hint );
	view_layout->addWidget( searchBar );
	view_layout->addWidget( m_descTree );

}


void PluginBrowser::showEvent( QShowEvent* event )
{
	SideBarWidget::showEvent( event );
	if( m_loaded ) { return; }
	m_loaded = true;
	// Add plugins to the tree
	addPlugins();

	// Resize
	m_descTree->header()->setSectionResizeMode( QHeaderView::ResizeToContents );

	// Hide empty roots
	updateRootVisibilities();
}


void PluginBrowser::updateRootVisibility( int rootIndex )
{
	QTreeWidgetItem * root = m_descTree->topLevelItem( rootIndex );
	root->setHidden( !root->childCount() );
}


void PluginBrowser::updateRootVisibilities()
{
	int rootCount = m_descTree->topLevelItemCount();
	for (int rootIndex = 0; rootIndex < rootCount; ++rootIndex)
	{
		updateRootVisibility( rootIndex );
	}
}


void PluginBrowser::onFilterChanged( const QString & filter )
{
	int rootCount = m_descTree->topLevelItemCount();
	for (int rootIndex = 0; rootIndex < rootCount; ++rootIndex)
	{
		QTreeWidgetItem * root = m_descTree->topLevelItem( rootIndex );

		int itemCount = root->childCount();
		for (int itemIndex = 0; itemIndex < itemCount; ++itemIndex)
		{
			QTreeWidgetItem * item = root->child( itemIndex );
			auto descWidget = static_cast<PluginDescWidget*>(m_descTree->itemWidget(item, 0));
			if (descWidget->name().contains(filter, Qt::CaseInsensitive))
			{
				item->setHidden( false );
			}
			else
			{
				item->setHidden( true );
			}
		}
	}
}


void PluginBrowser::addPlugins()
{
	// Add a root node to the plugin tree with the specified `label` and return it
	const auto addRoot = [this](auto label)
	{
		const auto root = new QTreeWidgetItem();
		root->setText(0, label);
		m_descTree->addTopLevelItem(root);
		return root;
	};

	// Add the plugin identified by `key` to the tree under the root node `root`
	const auto addPlugin = [this](const auto& key, auto root)
	{
		const auto item = new QTreeWidgetItem();
		root->addChild(item);
		m_descTree->setItemWidget(item, 0, new PluginDescWidget(key, m_descTree));
	};

	// Remove any existing plugins from the tree
	m_descTree->clear();

	// Fetch and sort all instrument plugin infos
	auto infos = getPluginFactory()->pluginInfos();
	QList<PluginFactory::PluginInfo> descs;
	for (const auto& info : infos)
	{
		if (info.type == Plugin::Type::Instrument)
		{
			descs << info;
		}
	}
	std::sort(descs.begin(), descs.end(),
		[](const auto& d1, const auto& d2)
		{
			return d1.displayName.compare(d2.displayName, Qt::CaseInsensitive) < 0;
		}
	);

	// Resolve a cached logo file to a pixmap, falling back to the generic logo
	const auto logoFor = [](const QString& logoFile, const QString& fallbackFile)
	{
		const QString& file = !logoFile.isEmpty() ? logoFile : fallbackFile;
		if (file.isEmpty()) { return QPixmap(); }
		return QPixmap(file);
	};

	// Add a root node to the tree for native LMMS plugins
	const auto lmmsRoot = addRoot("LMMS");
	lmmsRoot->setExpanded(true);

	// Add all of the plugins to the tree
	for (const auto& info : descs)
	{
		if (info.hasSubPluginFeatures)
		{
			// Sort the cached sub plugin entries by display name
			auto subs = info.subPlugins;
			std::sort(subs.begin(), subs.end(),
				[](const auto& l, const auto& r)
				{
					return QString::compare(l.displayName, r.displayName, Qt::CaseInsensitive) < 0;
				}
			);

			// Create a root node for this plugin and add the subplugins under it
			const auto root = addRoot(info.displayName);
			for (const auto& sub : subs)
			{
				PluginBrowserEntry entry;
				entry.pluginName = info.name();
				entry.keyName = sub.name;
				entry.displayName = sub.displayName;
				entry.description = sub.description;
				entry.logo = logoFor(sub.logoFile, info.logoFile);
				entry.attributes = sub.attributes;
				entry.hasSubPluginFeatures = true;
				addPlugin(entry, root);
			}
		}
		else
		{
			PluginBrowserEntry entry;
			entry.pluginName = info.name();
			entry.keyName = info.internalName;
			entry.displayName = info.displayName;
			entry.description = info.description;
			entry.logo = logoFor(info.logoFile, QString());
			entry.hasSubPluginFeatures = false;
			addPlugin(entry, lmmsRoot);
		}
	}
}




PluginDescWidget::PluginDescWidget(const PluginBrowserEntry &_entry,
							QWidget * _parent ) :
	QWidget( _parent ),
	m_entry( _entry ),
	m_pluginKey( nullptr, _entry.keyName, _entry.attributes ),
	m_logo( _entry.logo.isNull() ? embed::getIconPixmap( "lmms-plugin-logo" ) : _entry.logo ),
	m_mouseOver( false )
{
	setFixedHeight( DEFAULT_HEIGHT );
	setMouseTracking( true );
	setCursor( Qt::PointingHandCursor );
	setToolTip(m_entry.hasSubPluginFeatures
		? m_entry.description
		: tr(m_entry.description.toUtf8().constData()));
}




QString PluginDescWidget::name() const
{
	return m_entry.displayName;
}




void PluginDescWidget::paintEvent( QPaintEvent * )
{

	QPainter p( this );

	// Paint everything according to the style sheet
	QStyleOption o;
	o.initFrom( this );
	style()->drawPrimitive( QStyle::PE_Widget, &o, &p, this );

	// Draw the rest
	const int s = 16 + ( 32 * ( qBound( 24, height(), 60 ) - 24 ) ) /
								( 60 - 24 );
	const QSize logo_size( s, s );
	QPixmap logo = m_logo.scaled( logo_size, Qt::KeepAspectRatio,
						Qt::SmoothTransformation );
	p.drawPixmap( 4, 4, logo );

	QFont f = p.font();
	if ( m_mouseOver )
	{
		f.setBold( true );
	}

	p.setFont( f );
	p.drawText( 10 + logo_size.width(), 15, m_entry.displayName);
}


#if (QT_VERSION >= QT_VERSION_CHECK(6, 0, 0))
void PluginDescWidget::enterEvent(QEnterEvent* event)
#else
void PluginDescWidget::enterEvent(QEvent* event)
#endif
{
	m_mouseOver = true;

	QWidget::enterEvent(event);
}




void PluginDescWidget::leaveEvent( QEvent * _e )
{
	m_mouseOver = false;

	QWidget::leaveEvent( _e );
}




void PluginDescWidget::mousePressEvent( QMouseEvent * _me )
{
	Engine::setDndPluginKey(&m_pluginKey);
	if ( _me->button() == Qt::LeftButton )
	{
		new StringPairDrag("instrument",
			m_entry.pluginName, m_logo, this);
		leaveEvent( _me );
	}
}


void PluginDescWidget::mouseDoubleClickEvent( QMouseEvent * _me )
{
	if ( _me->button() == Qt::LeftButton )
	{
		TrackContainer* targetContainer = Engine::getSong();
		if (getGUI() && getGUI()->patternEditor() && getGUI()->patternEditor()->isVisible() && getGUI()->patternEditor()->isActiveWindow())
		{
			targetContainer = Engine::patternStore();
		}
		openInTrackContainer( targetContainer, m_entry.pluginName );
	}
}


void PluginDescWidget::contextMenuEvent(QContextMenuEvent* e)
{
	QMenu contextMenu(this);
	contextMenu.addAction(
		tr("Send to Song Editor (new track)"),
		[=, this]{ openInTrackContainer(Engine::getSong(), m_entry.pluginName); }
	);
	contextMenu.addAction(
		tr("Send to Pattern Editor (new track)"),
		[=, this]{ openInTrackContainer(Engine::patternStore(), m_entry.pluginName); }
	);
	contextMenu.exec(e->globalPos());
}


void PluginDescWidget::openInNewInstrumentTrack(QString value)
{
	openInTrackContainer(Engine::getSong(), value);
}


void PluginDescWidget::openInTrackContainer(lmms::TrackContainer* tc, QString value)
{
	if (!tc) { tc = Engine::getSong(); }
	auto it = dynamic_cast<InstrumentTrack*>(Track::create(Track::Type::Instrument, tc));
	auto ilt = new InstrumentLoaderThread(this, it, value);
	connect(ilt, &QThread::finished, this, [tc, it]() {
		auto findAndOpenWindow = [it](TrackContainerView* tcv) {
			if (!tcv) { return false; }
			for (TrackView* tv : tcv->trackViews())
			{
				if (tv && tv->getTrack() == it)
				{
					if (auto itv = dynamic_cast<InstrumentTrackView*>(tv))
					{
						itv->getInstrumentTrackWindow()->toggleVisibility(true);
					}
					return true;
				}
			}
			return false;
		};

		if (tc == Engine::patternStore() && getGUI() && getGUI()->patternEditor())
		{
			if (findAndOpenWindow(getGUI()->patternEditor()->m_editor)) { return; }
		}
		if (getGUI() && getGUI()->songEditor())
		{
			findAndOpenWindow(getGUI()->songEditor()->m_editor);
		}
	});
	connect(ilt, &QThread::finished, ilt, &QObject::deleteLater);
	ilt->start();
}


} // namespace lmms::gui

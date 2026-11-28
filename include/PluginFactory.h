/*
 * PluginFactory.h
 *
 * Copyright (c) 2015 Lukas W <lukaswhl/at/gmail.com>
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

#ifndef LMMS_PLUGIN_FACTORY_H
#define LMMS_PLUGIN_FACTORY_H

#include <memory>
#include <string>
#include <vector>

#include <QFileInfo>
#include <QList>
#include <QMutex>
#include <QString>

#include "lmms_export.h"
#include "Plugin.h"

class QLibrary;  // IWYU pragma: keep

namespace lmms
{

class LMMS_EXPORT PluginFactory
{
public:
	struct PluginInfo
	{
		QString name() const;

		QFileInfo file;
		std::shared_ptr<QLibrary> library = nullptr;
		Plugin::Descriptor* descriptor = nullptr;

		// Cached descriptor metadata. Populated during discovery even when
		// the plugin library has not been loaded yet (lazy loading), so
		// plugin browsers can list plugins without loading their DLLs.
		QString internalName;   //!< Plugin::Descriptor::name
		QString displayName;
		QString description;
		QString author;
		int version = 0;
		Plugin::Type type = Plugin::Type::Undefined;
		QString supportedFileTypes; //!< csv list of extensions
		QString logoFile;           //!< path to cached logo pixmap (may be empty)
		bool hasSubPluginFeatures = false;

		struct SubPluginMeta
		{
			QString name;        //!< descriptive key name
			QString displayName;
			QString description;
			QString fileExtensions; //!< csv list of extensions
			QString logoFile;
			Plugin::Descriptor::SubPluginFeatures::Key::AttributeMap attributes;
		};
		QList<SubPluginMeta> subPlugins;

		bool isLoaded() const { return descriptor != nullptr; }
		//! Whether this entry refers to a discovered plugin at all.
		//! Note: unlike isLoaded(), this does not require the DLL to be loaded.
		bool isNull() const { return file.filePath().isEmpty(); }
	};
	using PluginInfoList = QList<PluginInfo>;
	using DescriptorMap = QMultiMap<Plugin::Type, Plugin::Descriptor*>;

	PluginFactory();
	~PluginFactory() = default;

	static void setupSearchPaths();
	static QList<QRegularExpression> getExcludePatterns(const char* envVar);

	/// Returns the singleton instance of PluginFactory. You won't need to call
	/// this directly, use pluginFactory instead.
	static PluginFactory* instance();

	/// Returns a list of all found plugins' descriptors.
	Plugin::DescriptorList descriptors() const;
	Plugin::DescriptorList descriptors(Plugin::Type type) const;

	struct PluginInfoAndKey
	{
		PluginInfo info;
		Plugin::Descriptor::SubPluginFeatures::Key key;
		bool isNull() const { return info.isNull(); }
	};

	/// Returns a list of all found plugins' PluginFactory::PluginInfo objects.
	PluginInfoList pluginInfos();
	/// Returns a plugin that support the given file extension
	PluginInfoAndKey pluginSupportingExtension(const QString& ext);

	/// Returns the PluginInfo object of the plugin with the given name.
	/// If the plugin is not found, an empty PluginInfo is returned (use
	/// PluginInfo::isNull() to check this).
	/// The plugin's library is loaded on demand if it is not loaded yet.
	PluginInfo pluginInfo(const char* name);

	/// Returns true if a plugin with the given internal name was discovered.
	/// Does not load the plugin's library.
	bool hasPlugin(const char* name) const;

	/// When loading a library fails during discovery, the error string is saved.
	/// It can be retrieved by calling this function.
	QString errorString(QString pluginName) const;

public slots:
	void discoverPlugins();

private:
	DescriptorMap m_descriptors;
	PluginInfoList m_pluginInfos;

	QMap<QString, PluginInfoAndKey> m_pluginByExt;
	std::vector<std::string> m_garbage; //!< cleaned up at destruction

	QHash<QString, QString> m_errors;

	mutable QMutex m_pluginMutex;   //!< guards lazy library loading
	bool m_cacheDirty = false;

	struct CachedPlugin
	{
		PluginInfo info;
		qint64 mtime = 0;
		qint64 size = 0;
	};
	QHash<QString, CachedPlugin> m_pluginCache;

	static std::unique_ptr<PluginFactory> s_instance;

	static void filterPlugins(QSet<QFileInfo>& files);

	void loadLibrary(PluginInfo& info);
	void harvestMeta(PluginInfo& info);
	void ensureLoaded(PluginInfo& info);
	bool fillFromCache(PluginInfo& info);
	void rebuildExtensionMap();
	void loadPluginCache();
	void savePluginCache();
	QString saveLogoPixmap(const class PixmapLoader* loader, const QFileInfo& file,
						const QString& discriminator = QString());
};

//Short-hand function
LMMS_EXPORT PluginFactory* getPluginFactory();


} // namespace lmms

#endif // LMMS_PLUGIN_FACTORY_H

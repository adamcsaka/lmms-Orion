/*
 * PluginFactory.cpp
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

#include "PluginFactory.h"

#include <QCoreApplication>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLibrary>
#include <QMutexLocker>
#include <QRegularExpression>
#include <QSaveFile>
#include <memory>
#include "lmmsconfig.h"

#include "ConfigManager.h"
#include "Plugin.h"
#include "embed.h"

// QT qHash specialization, needs to be in global namespace
qint64 qHash(const QFileInfo& fi)
{
	return qHash(fi.absoluteFilePath());
}

namespace lmms
{


#ifdef LMMS_BUILD_WIN32
	QStringList nameFilters("*.dll");
#else
	QStringList nameFilters("lib*.so");
#endif

std::unique_ptr<PluginFactory> PluginFactory::s_instance;

PluginFactory::PluginFactory()
{
	setupSearchPaths();
	discoverPlugins();
}

void PluginFactory::setupSearchPaths()
{
	// Adds a search path relative to the main executable if the path exists.
	auto addRelativeIfExists = [](const QString & path) {
		QDir dir(qApp->applicationDirPath());
		if (!path.isEmpty() && dir.cd(path)) {
			QDir::addSearchPath("plugins", dir.absolutePath());
		}
	};

	// We're either running LMMS installed on an Unixoid or we're running a
	// portable version like we do on Windows.
	// We want to find our plugins in both cases:
	//  (a) Installed (Unix):
	//      e.g. binary at /usr/bin/lmms - plugin dir at /usr/lib/lmms/
	//  (b) Portable:
	//      e.g. binary at "C:/Program Files/LMMS/lmms.exe"
	//           plugins at "C:/Program Files/LMMS/plugins/"

#ifndef LMMS_BUILD_WIN32
	addRelativeIfExists("../lib/lmms"); // Installed
#endif
	addRelativeIfExists("plugins"); // Portable
#ifdef PLUGIN_DIR // We may also have received a relative directory via a define
	addRelativeIfExists(PLUGIN_DIR);
#endif
	// Or via an environment variable:
	if (const char* env_path = std::getenv("LMMS_PLUGIN_DIR"))
		QDir::addSearchPath("plugins", env_path);

	QDir::addSearchPath("plugins", ConfigManager::inst()->workingDir() + "plugins");
}

PluginFactory* PluginFactory::instance()
{
	if (s_instance == nullptr)
		s_instance = std::make_unique<PluginFactory>();

	return s_instance.get();
}

PluginFactory* getPluginFactory()
{
	return PluginFactory::instance();
}

Plugin::DescriptorList PluginFactory::descriptors() const
{
	QMutexLocker lock(&m_pluginMutex);
	return m_descriptors.values();
}

Plugin::DescriptorList PluginFactory::descriptors(Plugin::Type type) const
{
	QMutexLocker lock(&m_pluginMutex);
	return m_descriptors.values(type);
}

PluginFactory::PluginInfoList PluginFactory::pluginInfos()
{
	QMutexLocker lock(&m_pluginMutex);
	return m_pluginInfos;
}

PluginFactory::PluginInfoAndKey PluginFactory::pluginSupportingExtension(const QString& ext)
{
	return m_pluginByExt.value(ext, PluginInfoAndKey());
}

PluginFactory::PluginInfo PluginFactory::pluginInfo(const char* name)
{
	QMutexLocker lock(&m_pluginMutex);
	for (PluginInfo& info : m_pluginInfos)
	{
		if (info.internalName == QLatin1String(name))
		{
			ensureLoaded(info);
			return info;
		}
	}
	return PluginInfo();
}

bool PluginFactory::hasPlugin(const char* name) const
{
	QMutexLocker lock(&m_pluginMutex);
	for (const PluginInfo& info : m_pluginInfos)
	{
		if (info.internalName == QLatin1String(name))
		{
			return true;
		}
	}
	return false;
}

QString PluginFactory::errorString(QString pluginName) const
{
	static QString notfound = qApp->translate("PluginFactory", "Plugin not found.");
	return m_errors.value(pluginName, notfound);
}

void PluginFactory::discoverPlugins()
{
	PluginInfoList pluginInfos;
	m_pluginByExt.clear();
	m_cacheDirty = false;

	QSet<QFileInfo> files;
	for (const QString& searchPath : QDir::searchPaths("plugins"))
	{
		auto discoveredPluginList = QDir(searchPath).entryInfoList(nameFilters);
		files.unite(QSet<QFileInfo>(discoveredPluginList.begin(), discoveredPluginList.end()));
	}

	// Apply any plugin filters from environment LMMS_EXCLUDE_PLUGINS
	filterPlugins(files);

	loadPluginCache();

	for (const QFileInfo& file : files)
	{
		PluginInfo info;
		info.file = file;

		// Fast path: reuse cached descriptor metadata and skip loading the DLL
		if (fillFromCache(info))
		{
			pluginInfos << info;
			continue;
		}

		loadLibrary(info);
		if (info.descriptor == nullptr)
		{
			continue;
		}

		harvestMeta(info);
		pluginInfos << info;
		m_cacheDirty = true;
	}

	m_pluginInfos = pluginInfos;
	rebuildExtensionMap();

	if (m_cacheDirty)
	{
		savePluginCache();
	}
}

// Loads the plugin library and resolves its descriptor. On failure the
// error is recorded in m_errors and info.library stays null.
void PluginFactory::loadLibrary(PluginInfo& info)
{
	auto library = std::make_shared<QLibrary>(info.file.absoluteFilePath());
	if (! library->load()) {
		m_errors[info.file.baseName()] = library->errorString();
		if (!info.internalName.isEmpty())
		{
			m_errors[info.internalName] = library->errorString();
		}
		qWarning("%s", library->errorString().toLocal8Bit().data());
		return;
	}

	Plugin::Descriptor* pluginDescriptor = nullptr;
	if (library->resolve("lmms_plugin_main"))
	{
		QString descriptorName = info.file.baseName() + "_plugin_descriptor";
		if( descriptorName.left(3) == "lib" )
		{
			descriptorName = descriptorName.mid(3);
		}

		pluginDescriptor = reinterpret_cast<Plugin::Descriptor*>(library->resolve(descriptorName.toUtf8().constData()));
		if(pluginDescriptor == nullptr)
		{
			qWarning() << qApp->translate("PluginFactory", "LMMS plugin %1 does not have a plugin descriptor named %2!").
						  arg(info.file.absoluteFilePath()).arg(descriptorName);
			return;
		}
	}

	if(pluginDescriptor)
	{
		info.library = library;
		info.descriptor = pluginDescriptor;
		m_descriptors.insert(pluginDescriptor->type, pluginDescriptor);
	}
}

// Extracts all GUI-relevant metadata from a loaded descriptor and stores
// it in the PluginInfo so it survives in the on-disk cache. Also extracts
// each plugin's logo pixmap into a PNG file because plugin artwork lives
// in the plugin DLL's Qt resources and is unavailable while unloaded.
void PluginFactory::harvestMeta(PluginInfo& info)
{
	const Plugin::Descriptor* d = info.descriptor;
	info.internalName = QString::fromUtf8(d->name);
	info.displayName = QString::fromUtf8(d->displayName);
	info.description = QString::fromUtf8(d->description);
	info.author = QString::fromUtf8(d->author);
	info.version = d->version;
	info.type = d->type;
	info.supportedFileTypes = d->supportedFileTypes
		? QString::fromUtf8(d->supportedFileTypes) : QString();
	info.hasSubPluginFeatures = d->subPluginFeatures != nullptr;
	info.logoFile = saveLogoPixmap(d->logo, info.file);

	if (d->subPluginFeatures)
	{
		Plugin::Descriptor::SubPluginFeatures::KeyList keys;
		d->subPluginFeatures->listSubPluginKeys(d, keys);
		for (const auto& key : keys)
		{
			PluginInfo::SubPluginMeta sm;
			sm.name = key.name;
			sm.attributes = key.attributes;
			sm.displayName = key.displayName();
			sm.description = key.description();
			sm.fileExtensions = key.additionalFileExtensions();
			QString discriminator = key.name;
			for (auto it = key.attributes.constBegin(); it != key.attributes.constEnd(); ++it)
			{
				discriminator += QLatin1Char('|') + it.key() + QLatin1Char('=') + it.value();
			}
			sm.logoFile = saveLogoPixmap(key.logo(), info.file, discriminator);
			info.subPlugins << sm;
		}
	}
}

// Lazily loads the plugin library for a cache-hit PluginInfo. Caller must
// hold m_pluginMutex.
void PluginFactory::ensureLoaded(PluginInfo& info)
{
	if (info.library != nullptr)
	{
		return;
	}
	loadLibrary(info);
}

void PluginFactory::rebuildExtensionMap()
{
	m_pluginByExt.clear();

	auto addSupportedFileTypes =
		[this](const QString& supportedFileTypes,
			const PluginInfo& info,
			const Plugin::Descriptor::SubPluginFeatures::Key* key = nullptr)
	{
		if(!supportedFileTypes.isNull())
		{
			for (const QString& ext : supportedFileTypes.split(','))
			{
				PluginInfoAndKey infoAndKey;
				infoAndKey.info = info;
				infoAndKey.key = key
					? *key
					: Plugin::Descriptor::SubPluginFeatures::Key();
				m_pluginByExt.insert(ext, infoAndKey);
			}
		}
	};

	for (const PluginInfo& info : m_pluginInfos)
	{
		addSupportedFileTypes(info.supportedFileTypes, info);

		for (const auto& sub : info.subPlugins)
		{
			Plugin::Descriptor::SubPluginFeatures::Key key(
				nullptr, sub.name, sub.attributes);
			addSupportedFileTypes(sub.fileExtensions, info, &key);
		}
	}
}

// Builds QList<QRegularExpression> based on environment variable envVar
QList<QRegularExpression> PluginFactory::getExcludePatterns(const char* envVar) {
	QList<QRegularExpression> excludePatterns;
	QString excludePatternString = std::getenv(envVar);

	if (!excludePatternString.isEmpty()) {
		QStringList patterns = excludePatternString.split(',');
		for (const QString& pattern : patterns) {
			if (pattern.trimmed().isEmpty()) {
				continue;
			}
			QRegularExpression regex(pattern.trimmed());
			if (regex.isValid()) {
				excludePatterns << regex;
			} else {
				qWarning() << "Invalid regular expression:" << pattern;
			}
		}
	}
	return excludePatterns;
}

// Filter plugins based on environment variable, e.g. export LMMS_EXCLUDE_PLUGINS="libcarla"
void PluginFactory::filterPlugins(QSet<QFileInfo>& files) {
	// Get filter
	QList<QRegularExpression> excludePatterns = getExcludePatterns("LMMS_EXCLUDE_PLUGINS");
	if (excludePatterns.isEmpty()) {
		return;
	}

  	// Get files to remove
	QSet<QFileInfo> filesToRemove;
	for (const QFileInfo& fileInfo : files) {
		bool exclude = false;
		QString filePath = fileInfo.filePath();

		for (const QRegularExpression& pattern : excludePatterns) {
			if (pattern.match(filePath).hasMatch()) {
				exclude = true;
				break;
			}
		}

		if (exclude) {
			filesToRemove.insert(fileInfo);
		}
	}

	// Remove them
	for (const QFileInfo& fileInfo : filesToRemove) {
		files.remove(fileInfo);
	}
}

QString PluginFactory::PluginInfo::name() const
{
	return internalName;
}

namespace
{

QString pluginCachePath()
{
	return ConfigManager::inst()->workingDir() + "plugin-cache.json";
}

QString pluginLogoDir()
{
	return ConfigManager::inst()->workingDir() + "plugin-logos/";
}

QJsonObject subPluginMetaToJson(const PluginFactory::PluginInfo::SubPluginMeta& sm)
{
	QJsonObject o;
	o["name"] = sm.name;
	o["displayName"] = sm.displayName;
	o["description"] = sm.description;
	o["fileExtensions"] = sm.fileExtensions;
	o["logoFile"] = sm.logoFile;
	QJsonObject attrs;
	for (auto it = sm.attributes.constBegin(); it != sm.attributes.constEnd(); ++it)
	{
		attrs[it.key()] = it.value();
	}
	o["attributes"] = attrs;
	return o;
}

} // namespace

void PluginFactory::loadPluginCache()
{
	QFile f(pluginCachePath());
	if (!f.open(QIODevice::ReadOnly))
	{
		return;
	}
	const QJsonObject root = QJsonDocument::fromJson(f.readAll()).object();
	if (root["version"].toInt() != 1)
	{
		return;
	}
	const QJsonObject plugins = root["plugins"].toObject();
	for (auto it = plugins.constBegin(); it != plugins.constEnd(); ++it)
	{
		PluginInfo info;
		info.file = QFileInfo(it.key());
		const QJsonObject o = it.value().toObject();
		info.internalName = o["name"].toString();
		info.displayName = o["displayName"].toString();
		info.description = o["description"].toString();
		info.author = o["author"].toString();
		info.version = o["version"].toInt();
		info.type = static_cast<Plugin::Type>(o["type"].toInt());
		info.supportedFileTypes = o["supportedFileTypes"].toString();
		info.logoFile = o["logoFile"].toString();
		info.hasSubPluginFeatures = o["hasSubPluginFeatures"].toBool();
		if (!info.logoFile.isEmpty() && !QFile::exists(info.logoFile))
		{
			info.logoFile.clear();
		}
		const QJsonArray subs = o["subPlugins"].toArray();
		for (const QJsonValue& v : subs)
		{
			const QJsonObject so = v.toObject();
			PluginInfo::SubPluginMeta sm;
			sm.name = so["name"].toString();
			sm.displayName = so["displayName"].toString();
			sm.description = so["description"].toString();
			sm.fileExtensions = so["fileExtensions"].toString();
			sm.logoFile = so["logoFile"].toString();
			if (!sm.logoFile.isEmpty() && !QFile::exists(sm.logoFile))
			{
				sm.logoFile.clear();
			}
			const QJsonObject attrs = so["attributes"].toObject();
			for (auto ait = attrs.constBegin(); ait != attrs.constEnd(); ++ait)
			{
				sm.attributes[ait.key()] = ait.value().toString();
			}
			info.subPlugins << sm;
		}
		m_pluginCache.insert(it.key(), CachedPlugin{info, o["mtime"].toVariant().toLongLong(), o["size"].toVariant().toLongLong()});
	}
}

bool PluginFactory::fillFromCache(PluginInfo& info)
{
	auto it = m_pluginCache.constFind(info.file.absoluteFilePath());
	if (it == m_pluginCache.constEnd())
	{
		return false;
	}
	const CachedPlugin& cp = it.value();
	if (cp.mtime != info.file.lastModified().toMSecsSinceEpoch()
		|| cp.size != info.file.size())
	{
		return false;
	}
	info.internalName = cp.info.internalName;
	info.displayName = cp.info.displayName;
	info.description = cp.info.description;
	info.author = cp.info.author;
	info.version = cp.info.version;
	info.type = cp.info.type;
	info.supportedFileTypes = cp.info.supportedFileTypes;
	info.logoFile = cp.info.logoFile;
	info.hasSubPluginFeatures = cp.info.hasSubPluginFeatures;
	info.subPlugins = cp.info.subPlugins;
	return true;
}

void PluginFactory::savePluginCache()
{
	QJsonObject plugins;
	for (const PluginInfo& info : m_pluginInfos)
	{
		if (info.internalName.isEmpty())
		{
			continue;
		}
		QJsonObject o;
		o["name"] = info.internalName;
		o["displayName"] = info.displayName;
		o["description"] = info.description;
		o["author"] = info.author;
		o["version"] = info.version;
		o["type"] = static_cast<int>(info.type);
		o["supportedFileTypes"] = info.supportedFileTypes;
		o["logoFile"] = info.logoFile;
		o["hasSubPluginFeatures"] = info.hasSubPluginFeatures;
		o["mtime"] = info.file.lastModified().toMSecsSinceEpoch();
		o["size"] = info.file.size();
		QJsonArray subs;
		for (const auto& sm : info.subPlugins)
		{
			subs << subPluginMetaToJson(sm);
		}
		o["subPlugins"] = subs;
		plugins[info.file.absoluteFilePath()] = o;
	}

	QJsonObject root;
	root["version"] = 1;
	root["plugins"] = plugins;

	QSaveFile f(pluginCachePath());
	if (f.open(QIODevice::WriteOnly)
		&& f.write(QJsonDocument(root).toJson(QJsonDocument::Compact)) >= 0)
	{
		f.commit();
	}
}

QString PluginFactory::saveLogoPixmap(const PixmapLoader* loader, const QFileInfo& file,
									  const QString& discriminator)
{
	if (loader == nullptr)
	{
		return QString();
	}
	const QPixmap pm = loader->pixmap();
	if (pm.isNull())
	{
		return QString();
	}
	QString base = file.completeBaseName();
	if (!discriminator.isEmpty())
	{
		base += QLatin1Char('_') + QString::number(qHash(discriminator));
	}
	const QString dir = pluginLogoDir();
	QDir().mkpath(dir);
	const QString path = dir + base + ".png";
	if (pm.save(path, "PNG"))
	{
		return path;
	}
	return QString();
}


} // namespace lmms

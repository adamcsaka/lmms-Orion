/*
 * ThemeManager.cpp - Centralized theme, styling, color palette, and wallpaper manager
 *
 * Copyright (c) 2026 LMMS Orion Team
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
 */

#include "ThemeManager.h"

#include <QApplication>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTextStream>
#include <QUrl>

#include "ConfigManager.h"
#include "Engine.h"
#include "GuiApplication.h"
#include "LmmsStyle.h"
#include "MainWindow.h"
#include "Song.h"

namespace lmms::gui {

// Fills in derived colors for presets saved before the extended color set existed.
static void fillDerivedThemeColors(ThemePreset& p)
{
	if (p.fieldColor.isEmpty()) { p.fieldColor = QColor(p.baseColor).darker(115).name(); }
	if (p.sliderColor.isEmpty()) { p.sliderColor = QColor(p.baseColor).lighter(135).name(); }
	if (p.headerColor.isEmpty()) { p.headerColor = QColor(p.baseColor).lighter(115).name(); }
}

static void assignAccentFields(ThemePreset& t, const QColor& color)
{
	t.accentColor = color.name();
	t.accentHover = color.lighter(115).name();
	t.barLineColor = color.name();
	t.noteColor = color.name();
	t.beatLineColor = color.darker(150).name();
	t.selectedColor = color.darker(130).name();
	t.textActive = (color.lightness() > 160) ? "#101010" : "#ffffff";
	if (t.borderColor.isEmpty()) { t.borderColor = color.name(); }
}

// Assigns one theme color field without applying the theme. Returns false for
// unknown keys. "accent" also refreshes its derived colors.
static bool assignThemeField(ThemePreset& t, const QString& key, const QColor& color)
{
	if (key == QLatin1String("accent")) { assignAccentFields(t, color); return true; }
	if (key == QLatin1String("accentHover")) { t.accentHover = color.name(); }
	else if (key == QLatin1String("textActive")) { t.textActive = color.name(); }
	else if (key == QLatin1String("textColor")) { t.textColor = color.name(); }
	else if (key == QLatin1String("base")) { t.baseColor = color.name(); }
	else if (key == QLatin1String("window")) { t.windowColor = color.name(); }
	else if (key == QLatin1String("border")) { t.borderColor = color.name(); }
	else if (key == QLatin1String("grid")) { t.gridColor = color.name(); }
	else if (key == QLatin1String("beatLine")) { t.beatLineColor = color.name(); }
	else if (key == QLatin1String("barLine")) { t.barLineColor = color.name(); }
	else if (key == QLatin1String("note")) { t.noteColor = color.name(); }
	else if (key == QLatin1String("selected")) { t.selectedColor = color.name(); }
	else if (key == QLatin1String("field")) { t.fieldColor = color.name(); }
	else if (key == QLatin1String("slider")) { t.sliderColor = color.name(); }
	else if (key == QLatin1String("header")) { t.headerColor = color.name(); }
	else { return false; }
	return true;
}

ThemeManager* ThemeManager::inst()
{
	static ThemeManager s_instance;
	return &s_instance;
}

ThemeManager::ThemeManager()
{
	initFactoryPresets();

	// Global default is Orion Obsidian Gold
	QString defName = ConfigManager::inst()->value("ui", "defaultthemename");
	if (defName.isEmpty()) { defName = "Orion Obsidian Gold"; }

	for (const auto& p : m_factoryPresets)
	{
		if (p.name == defName)
		{
			m_globalDefaultTheme = p;
			break;
		}
	}
	if (m_globalDefaultTheme.name.isEmpty() && !m_factoryPresets.isEmpty())
	{
		m_globalDefaultTheme = m_factoryPresets.first();
	}

	m_currentTheme = m_globalDefaultTheme;
}

void ThemeManager::initFactoryPresets()
{
	m_factoryPresets.clear();

	// 1. Orion Obsidian Gold (Signature LMMS Orion Theme)
	{
		ThemePreset p;
		p.name = "Orion Obsidian Gold";
		p.baseColor = "#18191c";
		p.windowColor = "#111214";
		p.accentColor = "#e5a93c";
		p.accentHover = "#f5ba55";
		p.textActive = "#1a1a1a";
		p.textColor = "#d6d9e0";
		p.gridColor = "#26272b";
		p.beatLineColor = "#7d5b1e";
		p.barLineColor = "#e5a93c";
		p.noteColor = "#e5a93c";
		p.selectedColor = "#996f24";
		p.borderColor = "#e5a93c";
		p.fieldColor = "#101114";
		p.sliderColor = "#33363c";
		p.headerColor = "#22242a";
		p.backgroundPic = "";
		m_factoryPresets.append(p);
	}

	// 2. Cyber Neon Cyan
	{
		ThemePreset p;
		p.name = "Cyber Neon Cyan";
		p.baseColor = "#12131d";
		p.windowColor = "#0b0c13";
		p.accentColor = "#00e5ff";
		p.accentHover = "#4debff";
		p.textActive = "#000000";
		p.textColor = "#d8e2f0";
		p.gridColor = "#1f2130";
		p.beatLineColor = "#9c27b0";
		p.barLineColor = "#00e5ff";
		p.noteColor = "#00e5ff";
		p.selectedColor = "#0277bd";
		p.borderColor = "#00e5ff";
		p.fieldColor = "#0a0b12";
		p.sliderColor = "#262a3d";
		p.headerColor = "#1a1d2e";
		p.backgroundPic = "";
		m_factoryPresets.append(p);
	}

	// 3. Studio Dark Lime
	{
		ThemePreset p;
		p.name = "Studio Dark Lime";
		p.baseColor = "#1d1e22";
		p.windowColor = "#131417";
		p.accentColor = "#10b981";
		p.accentHover = "#34d399";
		p.textActive = "#ffffff";
		p.textColor = "#e2e8f0";
		p.gridColor = "#282a30";
		p.beatLineColor = "#065f46";
		p.barLineColor = "#10b981";
		p.noteColor = "#10b981";
		p.selectedColor = "#047857";
		p.borderColor = "#10b981";
		p.fieldColor = "#121316";
		p.sliderColor = "#33353b";
		p.headerColor = "#26282e";
		p.backgroundPic = "";
		m_factoryPresets.append(p);
	}

	// 4. Solarized Amber
	{
		ThemePreset p;
		p.name = "Solarized Amber";
		p.baseColor = "#1c2128";
		p.windowColor = "#14171d";
		p.accentColor = "#f59e0b";
		p.accentHover = "#fbbf24";
		p.textActive = "#1c2128";
		p.textColor = "#e5e9f0";
		p.gridColor = "#2d333b";
		p.beatLineColor = "#92400e";
		p.barLineColor = "#f59e0b";
		p.noteColor = "#f59e0b";
		p.selectedColor = "#b45309";
		p.borderColor = "#f59e0b";
		p.fieldColor = "#12151a";
		p.sliderColor = "#333a44";
		p.headerColor = "#252b34";
		p.backgroundPic = "";
		m_factoryPresets.append(p);
	}

	// 5. Classic LMMS
	{
		ThemePreset p;
		p.name = "Classic LMMS";
		p.baseColor = "#2c2d30";
		p.windowColor = "#141616";
		p.accentColor = "#0bd556";
		p.accentHover = "#27e06a";
		p.textActive = "#ffffff";
		p.textColor = "#d1d8e4";
		p.gridColor = "#292929";
		p.beatLineColor = "#4a3bba";
		p.barLineColor = "#8173fe";
		p.noteColor = "#0bd556";
		p.selectedColor = "#064d79";
		p.borderColor = "#5c6b7a";
		p.fieldColor = "#1a1b1d";
		p.sliderColor = "#3f4145";
		p.headerColor = "#33343a";
		p.backgroundPic = "";
		m_factoryPresets.append(p);
	}
}

void ThemeManager::ensureBaseStyleSheetLoaded()
{
	if (m_baseStyleSheet.isEmpty())
	{
		QFile file("resources:style.css");
		if (file.open(QIODevice::ReadOnly)) { m_baseStyleSheet = QString::fromUtf8(file.readAll()); }
	}
}

void ThemeManager::applyTheme(const ThemePreset& preset, bool markProject)
{
	ensureBaseStyleSheetLoaded();
	m_currentTheme = preset;
	fillDerivedThemeColors(m_currentTheme);

	if (markProject)
	{
		m_currentTheme.isProjectTheme = true;
		if (Engine::getSong()) { Engine::getSong()->setModified(); }
	}

	// Dynamic QSS application
	QString dynamicQss = generateThemeQss(m_currentTheme);
	qApp->setStyleSheet(m_baseStyleSheet + "\n" + dynamicQss);

	// Keep the application palette in sync with the theme: the window/panel
	// gray (instrument windows, controller rack, effect chain...) follows the
	// Base Color, input fields follow the Input Fields Color. This makes those
	// large gray areas editable from the theme color chooser too.
	QPalette appPalette = qApp->palette();
	appPalette.setColor(QPalette::Window, QColor(m_currentTheme.baseColor));
	appPalette.setColor(QPalette::Button, QColor(m_currentTheme.baseColor));
	if (!m_currentTheme.fieldColor.isEmpty())
	{
		appPalette.setColor(QPalette::Base, QColor(m_currentTheme.fieldColor));
	}
	qApp->setPalette(appPalette);
	if (LmmsStyle::s_palette != nullptr) { *LmmsStyle::s_palette = appPalette; }

	// Workspace background application
	if (getGUI() && getGUI()->mainWindow())
	{
		getGUI()->mainWindow()->setWorkspaceBackground(m_currentTheme.backgroundPic,
				m_currentTheme.backgroundPicAlign);
	}

	emit themeChanged(m_currentTheme);
}

void ThemeManager::applyThemeByName(const QString& name)
{
	for (const auto& p : m_factoryPresets)
	{
		if (p.name.compare(name, Qt::CaseInsensitive) == 0)
		{
			applyTheme(p);
			return;
		}
	}

	// Check user preset file
	QString userDir = ConfigManager::inst()->workingDir() + "themes/";
	QString path = userDir + name + ".lmms-theme";
	ThemePreset p;
	if (loadPresetFromFile(path, p)) { applyTheme(p); }
}

void ThemeManager::setAccentColor(const QColor& color)
{
	if (!color.isValid()) return;
	assignAccentFields(m_currentTheme, color);
	applyTheme(m_currentTheme, true);
}

void ThemeManager::setBorderColor(const QColor& color)
{
	if (!color.isValid()) return;
	m_currentTheme.borderColor = color.name();
	applyTheme(m_currentTheme, true);
}

void ThemeManager::setBaseColor(const QColor& color)
{
	if (!color.isValid()) return;
	m_currentTheme.baseColor = color.name();
	applyTheme(m_currentTheme, true);
}

void ThemeManager::setWindowColor(const QColor& color)
{
	if (!color.isValid()) return;
	m_currentTheme.windowColor = color.name();
	applyTheme(m_currentTheme, true);
}

QString ThemeManager::colorValue(const QString& key) const
{
	const auto& t = m_currentTheme;
	if (key == QLatin1String("accent")) { return t.accentColor; }
	if (key == QLatin1String("accentHover")) { return t.accentHover; }
	if (key == QLatin1String("textActive")) { return t.textActive; }
	if (key == QLatin1String("textColor")) { return t.textColor; }
	if (key == QLatin1String("base")) { return t.baseColor; }
	if (key == QLatin1String("window")) { return t.windowColor; }
	if (key == QLatin1String("border")) { return t.borderColor.isEmpty() ? t.accentColor : t.borderColor; }
	if (key == QLatin1String("grid")) { return t.gridColor; }
	if (key == QLatin1String("beatLine")) { return t.beatLineColor; }
	if (key == QLatin1String("barLine")) { return t.barLineColor; }
	if (key == QLatin1String("note")) { return t.noteColor; }
	if (key == QLatin1String("selected")) { return t.selectedColor; }
	if (key == QLatin1String("field")) { return t.fieldColor; }
	if (key == QLatin1String("slider")) { return t.sliderColor; }
	if (key == QLatin1String("header")) { return t.headerColor; }
	return QString();
}

void ThemeManager::setThemeColor(const QString& key, const QColor& color)
{
	if (!color.isValid()) { return; }

	// The accent color drives several derived colors, keep using its dedicated setter.
	if (key == QLatin1String("accent"))
	{
		setAccentColor(color);
		return;
	}

	auto& t = m_currentTheme;
	if (assignThemeField(t, key, color))
	{
		applyTheme(m_currentTheme, true);
	}
}

void ThemeManager::setThemeColors(const QMap<QString, QColor>& colors)
{
	bool changed = false;
	for (auto it = colors.constBegin(); it != colors.constEnd(); ++it)
	{
		if (it.value().isValid() && assignThemeField(m_currentTheme, it.key(), it.value()))
		{
			changed = true;
		}
	}
	if (changed) { applyTheme(m_currentTheme, true); }
}

void ThemeManager::setBackgroundPicture(const QString& path)
{
	m_currentTheme.backgroundPic = path;
	applyTheme(m_currentTheme, true);
}

void ThemeManager::clearBackgroundPicture()
{
	m_currentTheme.backgroundPic = "";
	applyTheme(m_currentTheme, true);
}

void ThemeManager::setBackgroundAlignment(int mode)
{
	if( m_currentTheme.backgroundPicAlign == mode ) { return; }
	m_currentTheme.backgroundPicAlign = mode;
	applyTheme(m_currentTheme, true);
}

const ElementStyle* ThemeManager::elementStyle(const QString& key) const
{
	auto it = m_currentTheme.elementStyles.constFind(key);
	return it == m_currentTheme.elementStyles.constEnd() ? nullptr : &it.value();
}

void ThemeManager::setElementStyle(const QString& key, const ElementStyle& style)
{
	m_currentTheme.elementStyles[key] = style;
	applyTheme(m_currentTheme, true);
}

void ThemeManager::clearElementStyle(const QString& key)
{
	m_currentTheme.elementStyles.remove(key);
	applyTheme(m_currentTheme, true);
}

void ThemeManager::resetToGlobalDefault()
{ applyTheme(m_globalDefaultTheme, false); }

bool ThemeManager::applyProjectThemes() const
{
	QString val = ConfigManager::inst()->value("ui", "applyprojectthemes");
	if (val.isEmpty()) return true; // default enabled
	return val.toInt() != 0;
}

void ThemeManager::setApplyProjectThemes(bool enable)
{ ConfigManager::inst()->setValue("ui", "applyprojectthemes", QString::number(enable ? 1 : 0)); }

void ThemeManager::saveProjectTheme(QDomDocument& doc, QDomElement& parent)
{
	if (!m_currentTheme.isProjectTheme && m_currentTheme.name == m_globalDefaultTheme.name)
	{
		// No custom project theme to serialize
		return;
	}

	QDomElement elem = doc.createElement("projecttheme");
	elem.setAttribute("preset", m_currentTheme.name);
	elem.setAttribute("base", m_currentTheme.baseColor);
	elem.setAttribute("window", m_currentTheme.windowColor);
	elem.setAttribute("accent", m_currentTheme.accentColor);
	elem.setAttribute("accentHover", m_currentTheme.accentHover);
	elem.setAttribute("textActive", m_currentTheme.textActive);
	elem.setAttribute("textColor", m_currentTheme.textColor);
	elem.setAttribute("grid", m_currentTheme.gridColor);
	elem.setAttribute("beatLine", m_currentTheme.beatLineColor);
	elem.setAttribute("barLine", m_currentTheme.barLineColor);
	elem.setAttribute("note", m_currentTheme.noteColor);
	elem.setAttribute("selected", m_currentTheme.selectedColor);
	elem.setAttribute(
		"border", m_currentTheme.borderColor.isEmpty() ? m_currentTheme.accentColor : m_currentTheme.borderColor);
	elem.setAttribute("field", m_currentTheme.fieldColor);
	elem.setAttribute("slider", m_currentTheme.sliderColor);
	elem.setAttribute("header", m_currentTheme.headerColor);

	// Store background image as relative path if located inside project directory
	QString bg = m_currentTheme.backgroundPic;
	if (!bg.isEmpty() && Engine::getSong())
	{
		QString projPath = Engine::getSong()->projectFileName();
		if (!projPath.isEmpty())
		{
			QDir projDir(QFileInfo(projPath).absolutePath());
			if (bg.startsWith(projDir.absolutePath())) { bg = projDir.relativeFilePath(bg); }
		}
	}
	elem.setAttribute("bg", bg);
	elem.setAttribute("bgalign", QString::number(m_currentTheme.backgroundPicAlign));
	if( !m_currentTheme.elementStyles.isEmpty() )
	{
		QJsonObject styles;
		for( auto it = m_currentTheme.elementStyles.constBegin();
				it != m_currentTheme.elementStyles.constEnd(); ++it )
		{
			QJsonObject s;
			s["color"] = it.value().color;
			s["texture"] = it.value().texture;
			s["opacity"] = it.value().opacity;
			styles[it.key()] = s;
		}
		elem.setAttribute("elemstyles", QString::fromUtf8(
				QJsonDocument(styles).toJson(QJsonDocument::Compact)));
	}
	elem.setAttribute("enabled", "1");

	parent.appendChild(elem);
}

void ThemeManager::loadProjectTheme(const QDomElement& elem, const QString& projectPath)
{
	if (!applyProjectThemes())
	{
		// User chose to ignore project-specific themes
		resetToGlobalDefault();
		return;
	}

	ThemePreset p;
	p.name = elem.attribute("preset", "Custom Project Theme");
	p.baseColor = elem.attribute("base", "#18191c");
	p.windowColor = elem.attribute("window", "#111214");
	p.accentColor = elem.attribute("accent", "#e5a93c");
	p.accentHover = elem.attribute("accentHover", "#f5ba55");
	p.textActive = elem.attribute("textActive", "#1a1a1a");
	p.textColor = elem.attribute("textColor", "#d6d9e0");
	p.gridColor = elem.attribute("grid", "#26272b");
	p.beatLineColor = elem.attribute("beatLine", "#7d5b1e");
	p.barLineColor = elem.attribute("barLine", "#e5a93c");
	p.noteColor = elem.attribute("note", "#e5a93c");
	p.selectedColor = elem.attribute("selected", "#996f24");
	p.borderColor = elem.attribute("border", p.accentColor);
	p.fieldColor = elem.attribute("field", "");
	p.sliderColor = elem.attribute("slider", "");
	p.headerColor = elem.attribute("header", "");
	fillDerivedThemeColors(p);

	QString bg = elem.attribute("bg", "");
	if (!bg.isEmpty())
	{
		if (QFileInfo(bg).isRelative() && !projectPath.isEmpty())
		{
			QDir dir(projectPath);
			QString absPath = dir.absoluteFilePath(bg);
			if (QFile::exists(absPath)) { p.backgroundPic = absPath; }
			else
			{
				p.backgroundPic = "";
			}
		}
		else if (QFile::exists(bg)) { p.backgroundPic = bg; }
		else
		{
			p.backgroundPic = "";
		}
	}
	else
	{
		p.backgroundPic = "";
	}
	p.backgroundPicAlign = elem.attribute("bgalign", "0").toInt();

	const QString stylesJson = elem.attribute("elemstyles", "");
	if( !stylesJson.isEmpty() )
	{
		QJsonDocument doc = QJsonDocument::fromJson(stylesJson.toUtf8());
		if( doc.isObject() )
		{
			const QJsonObject styles = doc.object();
			for( auto it = styles.constBegin(); it != styles.constEnd(); ++it )
			{
				const QJsonObject s = it.value().toObject();
				ElementStyle es;
				es.color = s["color"].toString();
				es.texture = s["texture"].toString();
				es.opacity = s["opacity"].toInt(255);
				p.elementStyles[it.key()] = es;
			}
		}
	}

	p.isProjectTheme = true;
	applyTheme(p, false);
}

bool ThemeManager::savePresetToFile(const QString& filePath, const ThemePreset& p)
{
	QJsonObject root;
	root["name"] = p.name;
	root["baseColor"] = p.baseColor;
	root["windowColor"] = p.windowColor;
	root["accentColor"] = p.accentColor;
	root["accentHover"] = p.accentHover;
	root["textActive"] = p.textActive;
	root["textColor"] = p.textColor;
	root["gridColor"] = p.gridColor;
	root["beatLineColor"] = p.beatLineColor;
	root["barLineColor"] = p.barLineColor;
	root["noteColor"] = p.noteColor;
	root["selectedColor"] = p.selectedColor;
	root["borderColor"] = p.borderColor.isEmpty() ? p.accentColor : p.borderColor;
	root["fieldColor"] = p.fieldColor;
	root["sliderColor"] = p.sliderColor;
	root["headerColor"] = p.headerColor;
	root["backgroundPic"] = p.backgroundPic;
	root["backgroundPicAlign"] = p.backgroundPicAlign;

	if( !p.elementStyles.isEmpty() )
	{
		QJsonObject styles;
		for( auto it = p.elementStyles.constBegin();
				it != p.elementStyles.constEnd(); ++it )
		{
			QJsonObject s;
			s["color"] = it.value().color;
			s["texture"] = it.value().texture;
			s["opacity"] = it.value().opacity;
			styles[it.key()] = s;
		}
		root["elementStyles"] = styles;
	}

	QJsonDocument doc(root);
	QFile f(filePath);
	QFileInfo fi(filePath);
	QDir().mkpath(fi.absolutePath());

	if (!f.open(QIODevice::WriteOnly)) { return false; }
	f.write(doc.toJson());
	return true;
}

bool ThemeManager::loadPresetFromFile(const QString& filePath, ThemePreset& p)
{
	QFile f(filePath);
	if (!f.open(QIODevice::ReadOnly)) { return false; }
	QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
	if (doc.isNull() || !doc.isObject()) { return false; }
	QJsonObject root = doc.object();
	p.name = root["name"].toString();
	p.baseColor = root["baseColor"].toString();
	p.windowColor = root["windowColor"].toString();
	p.accentColor = root["accentColor"].toString();
	p.accentHover = root["accentHover"].toString();
	p.textActive = root["textActive"].toString();
	p.textColor = root["textColor"].toString();
	p.gridColor = root["gridColor"].toString();
	p.beatLineColor = root["beatLineColor"].toString();
	p.barLineColor = root["barLineColor"].toString();
	p.noteColor = root["noteColor"].toString();
	p.selectedColor = root["selectedColor"].toString();
	p.borderColor = root["borderColor"].toString();
	if (p.borderColor.isEmpty()) p.borderColor = p.accentColor;
	p.fieldColor = root["fieldColor"].toString();
	p.sliderColor = root["sliderColor"].toString();
	p.headerColor = root["headerColor"].toString();
	fillDerivedThemeColors(p);
	p.backgroundPic = root["backgroundPic"].toString();
	p.backgroundPicAlign = root["backgroundPicAlign"].toInt(0);

	const QJsonObject styles = root["elementStyles"].toObject();
	for( auto it = styles.constBegin(); it != styles.constEnd(); ++it )
	{
		const QJsonObject s = it.value().toObject();
		ElementStyle es;
		es.color = s["color"].toString();
		es.texture = s["texture"].toString();
		es.opacity = s["opacity"].toInt(255);
		p.elementStyles[it.key()] = es;
	}
	return true;
}

QString ThemeManager::generateThemeQss(const ThemePreset& p) const
{
	QString qss;
	QTextStream ts(&qss);

	QColor base(p.baseColor);
	QColor accent(p.accentColor);
	QColor win(p.windowColor);
	QColor border = p.borderColor.isEmpty() ? accent : QColor(p.borderColor);

	// Titlebar gradients:
	// Active subwindow titlebar: tinted by accent / border color
	QColor activeTitleStart = accent.darker(175);
	QColor activeTitleEnd = accent.darker(240);

	// Inactive subwindow titlebar: harmonious base tone
	QColor inactiveTitleStart = base.lighter(130);
	QColor inactiveTitleEnd = base.darker(110);

	// Menu, Docks, Buttons
	QColor menuBg = base.darker(115);
	QColor dockTitleBg = base.lighter(115);
	QColor trackBtnBg = base.lighter(115);
	QColor trackBtnBorder = base.lighter(135);
	QColor mixerBg = base.darker(110);

	ts << "\n/* --- DYNAMIC THEME: " << p.name << " --- */\n";

	// QMdiArea (Workspace background)
	ts << "QMdiArea {\n"
	   << "    background-color: " << p.windowColor << ";\n"
	   << "}\n";

	// Subwindows and Window Frames
	ts << "\n/* Subwindows and Window Frames */\n"
	   << "lmms--gui--SubWindow {\n"
	   << "    color: qlineargradient(spread:pad, x1:0, y1:0, x2:0, y2:1, stop:0 " << inactiveTitleStart.name()
	   << ", stop:1 " << inactiveTitleEnd.name() << ");\n"
	   << "    qproperty-activeColor: qlineargradient(spread:pad, x1:0, y1:0, x2:0, y2:1, stop:0 "
	   << activeTitleStart.name() << ", stop:1 " << activeTitleEnd.name() << ");\n"
	   << "    qproperty-borderColor: " << border.name() << ";\n"
	   << "}\n"
	   << "lmms--gui--SubWindow > QLabel {\n"
	   << "    color: " << p.textColor << ";\n"
	   << "    font-weight: bold;\n"
	   << "}\n";

	// Main Panels, Toolbars, SideBars, Menus, Status Bar, Docks
	ts << "\n/* Panels, Toolbars, Sidebars, Menus, Docks */\n"
	   << "QWidget#mainToolbar, QToolBar, lmms--gui--SideBar {\n"
	   << "    background-color: " << p.baseColor << ";\n"
	   << "    border: none;\n"
	   << "}\n"
	   << "QMenuBar {\n"
	   << "    background-color: " << p.baseColor << ";\n"
	   << "    color: " << p.textColor << ";\n"
	   << "}\n"
	   << "QMenu {\n"
	   << "    background-color: " << menuBg.name() << ";\n"
	   << "    color: " << p.textColor << ";\n"
	   << "    border: 1px solid " << border.name() << ";\n"
	   << "}\n"
	   << "QStatusBar {\n"
	   << "    background-color: " << p.baseColor << ";\n"
	   << "    color: " << p.textColor << ";\n"
	   << "}\n"
	   << "QDockWidget {\n"
	   << "    background-color: " << p.baseColor << ";\n"
	   << "    color: " << p.textColor << ";\n"
	   << "}\n"
	   << "QDockWidget::title {\n"
	   << "    background-color: " << dockTitleBg.name() << ";\n"
	   << "    color: " << p.textColor << ";\n"
	   << "}\n"
	   << "lmms--gui--TrackLabelButton {\n"
	   << "    background-color: " << trackBtnBg.name() << ";\n"
	   << "    border: 1px solid " << trackBtnBorder.name() << ";\n"
	   << "}\n"
	   << "lmms--gui--MixerChannelView {\n"
	   << "    background-color: " << mixerBg.name() << ";\n"
	   << "}\n";

	// Checked buttons and active toggle states
	ts << "QToolButton:checked, QPushButton:checked {\n"
	   << "    background-color: " << p.accentColor << ";\n"
	   << "    color: " << p.textActive << ";\n"
	   << "    border: 1px solid " << p.accentHover << ";\n"
	   << "}\n";

	// Hover highlight
	ts << "QToolButton:hover, QPushButton:hover {\n"
	   << "    border: 1px solid " << p.accentColor << ";\n"
	   << "}\n";

	// Selected tabs
	ts << "QTabBar::tab:selected {\n"
	   << "    background-color: " << p.baseColor << ";\n"
	   << "    border-top: 2px solid " << p.accentColor << ";\n"
	   << "    color: " << p.textActive << ";\n"
	   << "}\n";

	// Knobs: Active arc and pointer indicator
	ts << "lmms--gui--Knob {\n"
	   << "    qproperty-lineActiveColor: " << p.accentColor << ";\n"
	   << "    qproperty-arcActiveColor: " << p.accentColor << ";\n"
	   << "}\n";

	// PianoRoll styling
	ts << "lmms--gui--PianoRoll {\n"
	   << "    background-color: " << p.windowColor << ";\n"
	   << "    qproperty-noteColor: " << p.noteColor << ";\n"
	   << "    qproperty-noteModeColor: " << p.noteColor << ";\n"
	   << "    qproperty-selectedNoteColor: " << p.selectedColor << ";\n"
	   << "    qproperty-barLineColor: " << p.barLineColor << ";\n"
	   << "    qproperty-beatLineColor: " << p.beatLineColor << ";\n"
	   << "    qproperty-lineColor: " << p.gridColor << ";\n"
	   << "}\n";

	// AutomationEditor styling
	ts << "lmms--gui--AutomationEditor {\n"
	   << "    background-color: " << p.windowColor << ";\n"
	   << "    qproperty-nodeInValueColor: " << p.accentColor << ";\n"
	   << "    qproperty-barLineColor: " << p.barLineColor << ";\n"
	   << "    qproperty-beatLineColor: " << p.beatLineColor << ";\n"
	   << "    qproperty-lineColor: " << p.gridColor << ";\n"
	   << "}\n";

	// Menu and List selections
	ts << "QMenu::item:selected {\n"
	   << "    background-color: " << p.accentColor << ";\n"
	   << "    color: " << p.textActive << ";\n"
	   << "}\n";
	ts << "QTreeWidget::item:selected, QTreeView::item:selected, QListWidget::item:selected {\n"
	   << "    background-color: " << p.accentColor << ";\n"
	   << "    color: " << p.textActive << ";\n"
	   << "}\n";

	// Progress bars
	ts << "QProgressBar::chunk {\n"
	   << "    background-color: " << p.accentColor << ";\n"
	   << "}\n";

	// Extended palette: input fields, sliders/scrollbars, headers & tooltips
	QColor field(p.fieldColor.isEmpty() ? base.darker(115).name() : p.fieldColor);
	QColor slider(p.sliderColor.isEmpty() ? base.lighter(135).name() : p.sliderColor);
	QColor header(p.headerColor.isEmpty() ? base.lighter(115).name() : p.headerColor);

	// General text color across common foreground widgets
	ts << "\n/* General text color */\n"
	   << "QLabel, QCheckBox, QGroupBox, QTreeWidget, QListWidget, QAbstractItemView {\n"
	   << "    color: " << p.textColor << ";\n"
	   << "}\n";

	// Input fields: line edits, text edits, spin boxes, combo boxes
	ts << "\n/* Input fields */\n"
	   << "QLineEdit, QTextEdit, QSpinBox, QDoubleSpinBox, QComboBox {\n"
	   << "    background-color: " << field.name() << ";\n"
	   << "    color: " << p.textColor << ";\n"
	   << "    border: 1px solid " << border.name() << ";\n"
	   << "    border-radius: 4px;\n"
	   << "    padding: 2px 4px;\n"
	   << "}\n"
	   << "QLineEdit:focus, QTextEdit:focus, QSpinBox:focus, QDoubleSpinBox:focus, QComboBox:focus {\n"
	   << "    border: 1px solid " << p.accentColor << ";\n"
	   << "}\n"
	   << "QComboBox::drop-down {\n"
	   << "    border: none;\n"
	   << "    width: 18px;\n"
	   << "}\n"
	   << "QComboBox QAbstractItemView {\n"
	   << "    background-color: " << field.name() << ";\n"
	   << "    color: " << p.textColor << ";\n"
	   << "    selection-background-color: " << p.accentColor << ";\n"
	   << "    selection-color: " << p.textActive << ";\n"
	   << "}\n";

	// Sliders and scrollbars
	ts << "\n/* Sliders and scrollbars */\n"
	   << "QScrollBar:horizontal {\n"
	   << "    border-top: 1px solid " << border.name() << ";\n"
	   << "    background: " << slider.name() << ";\n"
	   << "    height: 12px;\n"
	   << "    margin: 0px 12px;\n"
	   << "}\n"
	   << "QScrollBar:vertical {\n"
	   << "    border-left: 1px solid " << border.name() << ";\n"
	   << "    background: " << slider.name() << ";\n"
	   << "    width: 12px;\n"
	   << "    margin: 12px 0px;\n"
	   << "}\n"
	   << "QScrollBar::handle:horizontal {\n"
	   << "    background: " << p.accentColor << ";\n"
	   << "    border: none;\n"
	   << "    border-radius: 4px;\n"
	   << "    min-width: 24px;\n"
	   << "}\n"
	   << "QScrollBar::handle:horizontal:hover {\n"
	   << "    background: " << p.accentHover << ";\n"
	   << "}\n"
	   << "QScrollBar::handle:horizontal:pressed {\n"
	   << "    background: " << accent.darker(140).name() << ";\n"
	   << "}\n"
	   << "QScrollBar::handle:vertical {\n"
	   << "    background: " << p.accentColor << ";\n"
	   << "    border: none;\n"
	   << "    border-radius: 4px;\n"
	   << "    min-height: 24px;\n"
	   << "}\n"
	   << "QScrollBar::handle:vertical:hover {\n"
	   << "    background: " << p.accentHover << ";\n"
	   << "}\n"
	   << "QScrollBar::handle:vertical:pressed {\n"
	   << "    background: " << accent.darker(140).name() << ";\n"
	   << "}\n"
	   << "QSlider::groove:horizontal {\n"
	   << "    background: " << slider.name() << ";\n"
	   << "    height: 6px;\n"
	   << "    border-radius: 3px;\n"
	   << "}\n"
	   << "QSlider::groove:vertical {\n"
	   << "    background: " << slider.name() << ";\n"
	   << "    width: 6px;\n"
	   << "    border-radius: 3px;\n"
	   << "}\n"
	   << "QSlider::handle:horizontal {\n"
	   << "    background: " << p.accentColor << ";\n"
	   << "    border: 1px solid " << border.name() << ";\n"
	   << "    border-radius: 7px;\n"
	   << "    width: 14px;\n"
	   << "    margin: -5px 0;\n"
	   << "}\n"
	   << "QSlider::handle:vertical {\n"
	   << "    background: " << p.accentColor << ";\n"
	   << "    border: 1px solid " << border.name() << ";\n"
	   << "    border-radius: 7px;\n"
	   << "    height: 14px;\n"
	   << "    margin: 0 -5px;\n"
	   << "}\n";

	// Group boxes, dock titles and tooltips
	ts << "\n/* Headers, group boxes and tooltips */\n"
	   << "QGroupBox {\n"
	   << "    background-color: " << header.name() << ";\n"
	   << "    color: " << p.textColor << ";\n"
	   << "    border: 1px solid " << border.name() << ";\n"
	   << "    border-radius: 6px;\n"
	   << "    margin-top: 10px;\n"
	   << "    padding-top: 6px;\n"
	   << "}\n"
	   << "QGroupBox::title {\n"
	   << "    subcontrol-origin: margin;\n"
	   << "    subcontrol-position: top left;\n"
	   << "    left: 8px;\n"
	   << "    padding: 0 4px;\n"
	   << "    color: " << p.textColor << ";\n"
	   << "}\n"
	   << "QDockWidget::title {\n"
	   << "    background-color: " << header.name() << ";\n"
	   << "    color: " << p.textColor << ";\n"
	   << "}\n"
	   << "QToolTip {\n"
	   << "    background-color: " << header.name() << ";\n"
	   << "    color: " << p.textColor << ";\n"
	   << "    border: 1px solid " << border.name() << ";\n"
	   << "}\n";

	// Per-element style overrides: custom color (may carry alpha) and/or a
	// generated texture tile. Emitted last so they win over the rules above.
	if( !p.elementStyles.isEmpty() )
	{
		auto selectorFor = []( const QString& key ) -> QString {
			static const QHash<QString, QString> selectors = {
				{ "panels", QStringLiteral(
					"QWidget#mainToolbar, QToolBar, lmms--gui--SideBar, QMenuBar, "
					"QDockWidget") },
				{ "inputs", QStringLiteral(
					"QLineEdit, QTextEdit, QSpinBox, QDoubleSpinBox, QComboBox") },
				{ "headers", QStringLiteral("QGroupBox, QDockWidget::title") },
				{ "buttons", QStringLiteral("QPushButton, QToolButton") },
				{ "tabs", QStringLiteral("QTabBar, QTabWidget::pane") },
				{ "menus", QStringLiteral("QMenu, QMenuBar") },
				{ "dialogs", QStringLiteral("QDialog, QMessageBox, QFileDialog, QInputDialog") },
				{ "lists", QStringLiteral(
					"QTreeWidget, QTreeView, QListWidget, QListView, QTableView, QTableWidget") },
				{ "scrollbars", QStringLiteral("QScrollBar") },
				{ "sliders", QStringLiteral("QSlider, lmms--gui--Fader, lmms--gui--AutomatableSlider") },
				{ "tooltips", QStringLiteral("QToolTip") },
				{ "statusBar", QStringLiteral("QStatusBar") },
				{ "trackControls", QStringLiteral(
					"lmms--gui--TrackView, lmms--gui--TrackLabelButton, lmms--gui--TrackOperationsWidget") },
				{ "timeline", QStringLiteral(
					"lmms--gui--TimeLineWidget, lmms--gui--PositionLine") },
				{ "songEditor", QStringLiteral("lmms--gui--SongEditor") },
				{ "patternEditor", QStringLiteral("lmms--gui--PatternEditor") },
				{ "pianoRoll", QStringLiteral("lmms--gui--PianoRoll") },
				{ "pianoKeys", QStringLiteral("lmms--gui--PianoView") },
				{ "automationEditor", QStringLiteral("lmms--gui--AutomationEditor") },
				{ "mixer", QStringLiteral(
					"lmms--gui--MixerView, lmms--gui--MixerChannelView") },
				{ "instrumentWindow", QStringLiteral("lmms--gui--InstrumentTrackWindow") },
				{ "controllerRack", QStringLiteral("lmms--gui--ControllerRackView") },
				{ "effectRack", QStringLiteral("lmms--gui--EffectRackView") },
				{ "effectView", QStringLiteral("lmms--gui--EffectView") },
			};
			return selectors.value( key );
		};

		for( auto it = p.elementStyles.constBegin();
				it != p.elementStyles.constEnd(); ++it )
		{
			const ElementStyle& es = it.value();
			const QString sel = selectorFor( it.key() );
			if( sel.isEmpty() || ( es.color.isEmpty() && es.texture.isEmpty() ) )
			{
				continue;
			}

			ts << "\n/* Element style: " << it.key() << " */\n"
			   << sel << " {\n";
			if( !es.color.isEmpty() )
			{
				const QColor c( es.color );
				if( c.isValid() )
				{
					if( c.alpha() == 255 )
					{
						ts << "    background-color: " << c.name() << ";\n";
					}
					else
					{
						ts << "    background-color: rgba("
						   << c.red() << ", " << c.green() << ", " << c.blue()
						   << ", " << c.alphaF() << ");\n";
					}
				}
			}
			if( !es.texture.isEmpty() && QFile::exists( es.texture ) )
			{
				// Plain absolute path (forward slashes) - file:/// URLs are
				// not resolved by the Qt style sheet parser.
				QString texPath = es.texture;
				texPath.replace( '\\', '/' );
				ts << "    background-image: url(\"" << texPath << "\");\n"
				   << "    background-repeat: repeat;\n";
			}
			ts << "}\n";
		}
	}

	return qss;
}

} // namespace lmms::gui

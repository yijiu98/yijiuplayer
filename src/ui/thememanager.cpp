#include "thememanager.h"

#include <QApplication>
#include <QEvent>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPalette>
#include <QStandardPaths>
#include <QStyle>
#include <QStyleFactory>
#include <QStyleHints>

ThemeManager &ThemeManager::instance()
{
    static ThemeManager manager;
    return manager;
}

ThemeManager::ThemeManager(QObject *parent)
    : QObject(parent)
{
}

QString ThemeManager::modeToString(Mode mode)
{
    switch (mode) {
    case Mode::System: return QStringLiteral("system");
    case Mode::Light:  return QStringLiteral("light");
    case Mode::Dark:   return QStringLiteral("dark");
    }
    return QStringLiteral("dark");
}

ThemeManager::Mode ThemeManager::modeFromString(const QString &text, Mode fallback)
{
    if (text == QLatin1String("system"))
        return Mode::System;
    if (text == QLatin1String("light"))
        return Mode::Light;
    if (text == QLatin1String("dark"))
        return Mode::Dark;
    return fallback;
}

void ThemeManager::initialize()
{
    if (m_initialized)
        return;
    m_initialized = true;

    QFile file(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)
               + QStringLiteral("/yijiuplayer.json"));
    if (file.open(QIODevice::ReadOnly)) {
        const QJsonObject o = QJsonDocument::fromJson(file.readAll()).object();
        m_mode = modeFromString(o.value(QStringLiteral("theme")).toString(), Mode::Dark);
    }

    if (auto *hints = QGuiApplication::styleHints()) {
        connect(hints, &QStyleHints::colorSchemeChanged, this, [this](Qt::ColorScheme) {
            if (m_mode == Mode::System)
                applyTheme();
        });
    }
    // 系统强调色或调色板变化时同步（如跟随系统模式下切换系统主题）
    qApp->installEventFilter(this);
    applyTheme();
}

bool ThemeManager::eventFilter(QObject *watched, QEvent *event)
{
    if (!m_applying && watched == qApp && event->type() == QEvent::ApplicationPaletteChange
        && m_mode == Mode::System) {
        applyTheme();
    }
    return QObject::eventFilter(watched, event);
}

bool ThemeManager::systemPrefersDark() const
{
    if (auto *hints = QGuiApplication::styleHints();
        hints->colorScheme() != Qt::ColorScheme::Unknown) {
        return hints->colorScheme() == Qt::ColorScheme::Dark;
    }
    if (QStyle *style = QApplication::style())
        return style->standardPalette().color(QPalette::Window).lightness() < 128;
    return true;
}

void ThemeManager::setMode(Mode mode)
{
    if (m_mode == mode && m_initialized)
        return;
    m_mode = mode;
    applyTheme();
}

void ThemeManager::applyTheme()
{
    m_applying = true;
    m_effectiveDark = (m_mode == Mode::Dark)
                      || (m_mode == Mode::System && systemPrefersDark());

    if (QStyle *fusion = QStyleFactory::create(QStringLiteral("Fusion")))
        QApplication::setStyle(fusion);

    const bool dark = m_effectiveDark;
    QPalette pal;
    const QColor windowColor = dark ? QColor(31, 33, 40) : QColor(245, 246, 248);
    const QColor baseColor = dark ? QColor(24, 26, 32) : QColor(255, 255, 255);
    const QColor altColor = dark ? QColor(34, 37, 46) : QColor(238, 240, 244);
    const QColor buttonColor = dark ? QColor(38, 41, 50) : QColor(236, 238, 242);
    const QColor textColor = dark ? QColor(230, 232, 238) : QColor(31, 41, 55);
    const QColor mutedText = dark ? QColor(123, 129, 144) : QColor(107, 114, 128);
    const QColor accent(59, 130, 246);
    const QColor border = dark ? QColor(58, 62, 75) : QColor(209, 213, 219);

    pal.setColor(QPalette::Window, windowColor);
    pal.setColor(QPalette::WindowText, textColor);
    pal.setColor(QPalette::Base, baseColor);
    pal.setColor(QPalette::AlternateBase, altColor);
    pal.setColor(QPalette::ToolTipBase, dark ? QColor(44, 47, 58) : QColor(255, 255, 255));
    pal.setColor(QPalette::ToolTipText, textColor);
    pal.setColor(QPalette::Text, textColor);
    pal.setColor(QPalette::Button, buttonColor);
    pal.setColor(QPalette::ButtonText, textColor);
    pal.setColor(QPalette::BrightText, QColor(248, 113, 113));
    pal.setColor(QPalette::Highlight, accent);
    pal.setColor(QPalette::HighlightedText, QColor(255, 255, 255));
    pal.setColor(QPalette::PlaceholderText, mutedText);
    pal.setColor(QPalette::Mid, border);
    pal.setColor(QPalette::Dark, dark ? QColor(15, 16, 20) : QColor(180, 184, 192));
    pal.setColor(QPalette::Shadow, dark ? QColor(10, 11, 14) : QColor(150, 154, 162));

    pal.setColor(QPalette::Disabled, QPalette::WindowText, mutedText);
    pal.setColor(QPalette::Disabled, QPalette::Text, mutedText);
    pal.setColor(QPalette::Disabled, QPalette::ButtonText, mutedText);
    pal.setColor(QPalette::Disabled, QPalette::Highlight, border);
    pal.setColor(QPalette::Disabled, QPalette::HighlightedText, mutedText);

    QApplication::setPalette(pal);
    qApp->setStyleSheet(buildStyleSheet(dark));
    m_applying = false;
    emit themeChanged();
}

QString ThemeManager::buildStyleSheet(bool dark)
{
    const QString window = dark ? QStringLiteral("#1f2128") : QStringLiteral("#f5f6f8");
    const QString panel = dark ? QStringLiteral("#262932") : QStringLiteral("#eceef2");
    const QString base = dark ? QStringLiteral("#181a20") : QStringLiteral("#ffffff");
    const QString text = dark ? QStringLiteral("#e6e8ee") : QStringLiteral("#1f2937");
    const QString muted = dark ? QStringLiteral("#7b8190") : QStringLiteral("#6b7280");
    const QString border = dark ? QStringLiteral("#3a3e4b") : QStringLiteral("#d1d5db");
    const QString hover = dark ? QStringLiteral("rgba(255,255,255,18)")
                               : QStringLiteral("rgba(0,0,0,14)");
    const QString pressed = dark ? QStringLiteral("rgba(255,255,255,30)")
                                 : QStringLiteral("rgba(0,0,0,26)");
    const QString accentTint = dark ? QStringLiteral("rgba(59,130,246,46)")
                                    : QStringLiteral("rgba(59,130,246,32)");

    return QStringLiteral(R"(
* {
    outline: none;
}
QMainWindow, QDialog {
    background: %1;
}
QWidget#playbackControls {
    background: %1;
    border-top: 1px solid %5;
}
QMenuBar {
    background: %1;
    color: %3;
    border-bottom: 1px solid %5;
    padding: 2px 4px;
}
QMenuBar::item {
    background: transparent;
    padding: 5px 10px;
    border-radius: 5px;
}
QMenuBar::item:selected, QMenuBar::item:pressed {
    background: %7;
}
QMenu {
    background: %2;
    color: %3;
    border: 1px solid %5;
    border-radius: 8px;
    padding: 5px;
}
QMenu::item {
    padding: 6px 28px 6px 12px;
    border-radius: 5px;
}
QMenu::item:selected {
    background: rgba(59,130,246,190);
    color: #ffffff;
}
QMenu::item:disabled {
    color: %4;
}
QMenu::separator {
    height: 1px;
    background: %5;
    margin: 5px 8px;
}
QMenu::indicator {
    width: 14px;
    height: 14px;
    margin-left: 4px;
}
QStatusBar {
    background: %1;
    color: %4;
    border-top: 1px solid %5;
    padding: 2px 8px;
}
QStatusBar::item {
    border: none;
}
QToolTip {
    background: %2;
    color: %3;
    border: 1px solid %5;
    border-radius: 5px;
    padding: 4px 8px;
}
QDockWidget {
    color: %3;
    border: none;
}
QDockWidget::title {
    background: transparent;
    padding: 2px;
}
QMainWindow::separator {
    background: transparent;
    width: 3px;
    height: 3px;
}
QMainWindow::separator:hover {
    background: #3b82f6;
}
QWidget#playlistTabBar {
    background: transparent;
    border-bottom: 1px solid %5;
}
QTabBar {
    background: transparent;
    border: none;
}
QTabBar::tab {
    background: transparent;
    color: %4;
    padding: 6px 12px;
    margin-right: 2px;
    border-bottom: 2px solid transparent;
}
QTabBar::tab:selected {
    color: %3;
    border-bottom: 2px solid #3b82f6;
    font-weight: bold;
}
QTabBar::tab:hover:!selected {
    color: %3;
    background: %7;
    border-top-left-radius: 5px;
    border-top-right-radius: 5px;
}
QTabBar::scroller {
    width: 18px;
}
QTabBar QToolButton {
    background: transparent;
    border: none;
    border-radius: 4px;
}
QToolButton {
    background: transparent;
    color: %3;
    border: none;
    border-radius: 6px;
    padding: 4px;
}
QToolButton:hover {
    background: %7;
}
QToolButton:pressed {
    background: %8;
}
QToolButton:checked {
    background: %9;
    color: #3b82f6;
}
QToolButton::menu-indicator {
    image: none;
    width: 0;
}
QPushButton {
    background: %2;
    color: %3;
    border: 1px solid %5;
    border-radius: 6px;
    padding: 5px 14px;
    min-height: 18px;
}
QPushButton:hover {
    border-color: #3b82f6;
    background: %7;
}
QPushButton:pressed {
    background: %8;
}
QPushButton:disabled {
    color: %4;
    background: transparent;
}
QLineEdit, QComboBox {
    background: %6;
    color: %3;
    border: 1px solid %5;
    border-radius: 6px;
    padding: 4px 8px;
    min-height: 18px;
    selection-background-color: #3b82f6;
}
QLineEdit:focus, QComboBox:focus {
    border-color: #3b82f6;
}
QComboBox::drop-down {
    border: none;
    width: 20px;
}
QComboBox QAbstractItemView {
    background: %2;
    color: %3;
    border: 1px solid %5;
    border-radius: 6px;
    padding: 4px;
    selection-background-color: #3b82f6;
    selection-color: #ffffff;
}
QTreeView, QListView {
    background: transparent;
    border: none;
    color: %3;
}
QHeaderView::section {
    background: transparent;
    color: %4;
    border: none;
    padding: 4px 8px;
}
QSlider::groove:horizontal {
    height: 4px;
    background: %5;
    border-radius: 2px;
}
QSlider::sub-page:horizontal {
    background: #3b82f6;
    border-radius: 2px;
}
QSlider::handle:horizontal {
    width: 12px;
    height: 12px;
    margin: -5px 0;
    border-radius: 6px;
    background: %3;
    border: 2px solid #3b82f6;
}
QSlider::handle:horizontal:hover {
    background: #ffffff;
}
QScrollBar:vertical {
    background: transparent;
    width: 8px;
    margin: 2px;
}
QScrollBar::handle:vertical {
    background: %4;
    border-radius: 3px;
    min-height: 24px;
}
QScrollBar::handle:vertical:hover {
    background: #3b82f6;
}
QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical,
QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical {
    background: transparent;
    height: 0;
}
QScrollBar:horizontal {
    background: transparent;
    height: 8px;
    margin: 2px;
}
QScrollBar::handle:horizontal {
    background: %4;
    border-radius: 3px;
    min-width: 24px;
}
QScrollBar::handle:horizontal:hover {
    background: #3b82f6;
}
QScrollBar::add-line:horizontal, QScrollBar::sub-line:horizontal,
QScrollBar::add-page:horizontal, QScrollBar::sub-page:horizontal {
    background: transparent;
    width: 0;
}
QProgressBar {
    background: %6;
    border: 1px solid %5;
    border-radius: 5px;
    text-align: center;
    color: %3;
}
QProgressBar::chunk {
    background: #3b82f6;
    border-radius: 4px;
}
QFileDialog QListView, QFileDialog QTreeView {
    background: %6;
}
)")
        .arg(window, panel, text, muted, border, base, hover, pressed, accentTint);
}

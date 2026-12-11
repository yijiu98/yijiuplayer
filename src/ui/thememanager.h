#ifndef THEMEMANAGER_H
#define THEMEMANAGER_H

#include <QObject>
#include <QString>

// 管理应用外观：Fusion 风格 + 深色/浅色/跟随系统。
// 通过 QPalette + QSS 统一控件观感，切换时发出 themeChanged 供图标等刷新。
class ThemeManager : public QObject
{
    Q_OBJECT
public:
    enum class Mode { System, Dark, Light };

    static ThemeManager &instance();

    void initialize();  // 在 main() 中提前调用，读取配置并应用，避免启动闪白
    Mode mode() const { return m_mode; }
    bool isDark() const { return m_effectiveDark; }

    static QString modeToString(Mode mode);
    static Mode modeFromString(const QString &text, Mode fallback = Mode::Dark);

public slots:
    void setMode(Mode mode);

signals:
    void themeChanged();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    explicit ThemeManager(QObject *parent = nullptr);
    bool systemPrefersDark() const;
    void applyTheme();
    static QString buildStyleSheet(bool dark);

    Mode m_mode = Mode::Dark;
    bool m_effectiveDark = true;
    bool m_applying = false;
    bool m_initialized = false;
};

#endif // THEMEMANAGER_H

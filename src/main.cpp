#include "ui/MainWindow.h"
#include "ui/dialogs/LoginDialog.h"
#include "ui/dialogs/AIR_SplashScreen.h"
#include "ui/dialogs/ChangePasswordDialog.h"
#include "db/UserDatabaseManager.h"
#include "db/DatabaseManager.h"
#include "core/Session.h"
#include <QApplication>
#include <QSettings>
#include <QMessageBox>
#include <QDebug>

// --- MAC COLOR FIX ---
#include <QStyleFactory>
#include <QPalette>
// ---------------------

int main(int argc, char *argv[]) {
    QApplication a(argc, argv);

    // App metadata — used by QSettings for preferences and system settings
    a.setApplicationName("AIR");
    a.setApplicationVersion("2.0.0");
    a.setOrganizationName("AIR_System");

// =========================================================================
// MAC-ONLY FIX: Prevent Mac Dark Mode from turning the UI black.
// Windows and Linux will completely ignore this block.
// =========================================================================
#ifdef Q_OS_MAC
    a.setStyle(QStyleFactory::create("Fusion"));

    QPalette lightPalette;
    lightPalette.setColor(QPalette::Window, QColor(240, 240, 240));
    lightPalette.setColor(QPalette::WindowText, Qt::black);
    lightPalette.setColor(QPalette::Base, Qt::white);
    lightPalette.setColor(QPalette::AlternateBase, QColor(240, 240, 240));
    lightPalette.setColor(QPalette::ToolTipBase, Qt::white);
    lightPalette.setColor(QPalette::ToolTipText, Qt::black);
    lightPalette.setColor(QPalette::Text, Qt::black);
    lightPalette.setColor(QPalette::Button, QColor(240, 240, 240));
    lightPalette.setColor(QPalette::ButtonText, Qt::black);
    lightPalette.setColor(QPalette::BrightText, Qt::red);
    lightPalette.setColor(QPalette::Link, QColor(42, 130, 218));
    lightPalette.setColor(QPalette::Highlight, QColor(42, 130, 218));
    lightPalette.setColor(QPalette::HighlightedText, Qt::white);

    a.setPalette(lightPalette);
#endif
// =========================================================================

    // 1. DATABASES
    // User store (creates the default admin account if missing) and the
    // accountancy database (also holds the audit trail).
    if (!UserDatabaseManager::instance().connect()) {
        qCritical() << "Could not connect to User Database. Exiting.";
        return -1;
    }
    if (!DatabaseManager::instance().connect()) {
        QMessageBox::critical(nullptr, "AIR", "The accountancy database could not be opened.");
        return -1;
    }

    // 2. SPLASH SCREEN (respects the "show at startup" preference)
    QSettings settings;
    if (settings.value("showSplash", true).toBool()) {
        AIRSplashScreen splash;
        int result = splash.exec();
        settings.setValue("showSplash", splash.shouldShowOnStartup());
        if (result != QDialog::Accepted) return 0;
    }

    // 3. LOGIN → MAIN WINDOW LOOP
    while (true) {
        LoginDialog login;
        if (login.exec() != QDialog::Accepted) {
            return 0;
        }

        // The default administrator password must be changed at first use.
        if (UserDatabaseManager::instance().isUsingDefaultPassword(login.getUsername())) {
            ChangePasswordDialog change(true);
            if (change.exec() != QDialog::Accepted) {
                DatabaseManager::instance().logAudit("LOGOUT", "Security", "Default password not changed");
                Session::instance().end();
                continue;
            }
        }

        MainWindow w;
        w.setUserRole(login.getRole());
        w.show();

        bool logoutClicked = false;
        QObject::connect(&w, &MainWindow::logoutRequested, [&]() {
            logoutClicked = true;
            w.close();
        });

        a.exec();
        if (!logoutClicked) DatabaseManager::instance().logAudit("LOGOUT", "Security", "Application closed");
        Session::instance().end();

        if (!logoutClicked) break;
    }

    return 0;
}

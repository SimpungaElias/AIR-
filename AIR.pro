TEMPLATE = app
TARGET = AIR
QT += core gui widgets sql printsupport svg

CONFIG += c++17
VERSION = 2.7.1

# Source Directories
INCLUDEPATH += src \
               src/core \
               src/db \
               src/modules \
               src/ui \
               src/ui/views \
               src/ui/dialogs

HEADERS += \
    src/core/Session.h \
    src/core/Safeguards.h \
    src/core/IaeaForms.h \
    src/core/Code10Forms.h \
    src/core/RadioSources.h \
    src/core/Submissions.h \
    src/core/Movements.h \
    src/ui/views/SubmissionsWidget.h \
    src/ui/views/RegulatorFormWidget.h \
    src/db/DatabaseManager.h \
    src/db/UserDatabaseManager.h \
    src/modules/ModuleSpec.h \
    src/utils/ReportGenerator.h \
    src/ui/Theme.h \
    src/ui/UiHelpers.h \
    src/ui/MainWindow.h \
    src/ui/dialogs/LoginDialog.h \
    src/ui/dialogs/AIR_SplashScreen.h \
    src/ui/dialogs/ReauthDialog.h \
    src/ui/dialogs/ChangePasswordDialog.h \
    src/ui/views/HomeWidget.h \
    src/ui/views/ReceiptWidget.h \
    src/ui/views/NLIWidget.h \
    src/ui/views/GeneralLedgerWidget.h \
    src/ui/views/MaterialCodeDialog.h \
    src/ui/views/AdminWidget.h \
    src/ui/views/BackupRestoreWidget.h \
    src/ui/views/LIIWidget.h \
    src/ui/views/MBRWidget.h \
    src/ui/views/RecordModuleWidget.h \
    src/ui/views/SqpEligibilityWidget.h \
    src/ui/views/DeclarationCalendarWidget.h \
    src/ui/views/AuditLogWidget.h \
    src/ui/views/SystemSettingsWidget.h \
    src/ui/views/TabbedPage.h

SOURCES += \
    src/main.cpp \
    src/core/Session.cpp \
    src/core/Safeguards.cpp \
    src/core/IaeaForms.cpp \
    src/core/Code10Forms.cpp \
    src/core/RadioSources.cpp \
    src/core/Submissions.cpp \
    src/core/Movements.cpp \
    src/ui/views/SubmissionsWidget.cpp \
    src/ui/views/RegulatorFormWidget.cpp \
    src/db/DatabaseManager.cpp \
    src/db/UserDatabaseManager.cpp \
    src/modules/ModuleCatalog.cpp \
    src/utils/ReportGenerator.cpp \
    src/ui/MainWindow.cpp \
    src/ui/dialogs/LoginDialog.cpp \
    src/ui/dialogs/AIR_SplashScreen.cpp \
    src/ui/dialogs/ReauthDialog.cpp \
    src/ui/dialogs/ChangePasswordDialog.cpp \
    src/ui/views/HomeWidget.cpp \
    src/ui/views/ReceiptWidget.cpp \
    src/ui/views/NLIWidget.cpp \
    src/ui/views/GeneralLedgerWidget.cpp \
    src/ui/views/AdminWidget.cpp \
    src/ui/views/BackupRestoreWidget.cpp \
    src/ui/views/LIIWidget.cpp \
    src/ui/views/MBRWidget.cpp \
    src/ui/views/RecordModuleWidget.cpp \
    src/ui/views/SqpEligibilityWidget.cpp \
    src/ui/views/DeclarationCalendarWidget.cpp \
    src/ui/views/AuditLogWidget.cpp \
    src/ui/views/SystemSettingsWidget.cpp

RESOURCES += resources.qrc

# Universal Mac App (Intel + Apple Silicon)
macx {
    QMAKE_APPLE_DEVICE_ARCHS = x86_64 arm64
}

# Application icons
macx {
    ICON = icons/air.icns
}

win32 {
    RC_ICONS = icons/air.ico
}

# Output Setup
DESTDIR = bin
OBJECTS_DIR = build/obj
MOC_DIR = build/moc
RCC_DIR = build/rcc
UI_DIR = build/ui

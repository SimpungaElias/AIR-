#include "RadioSources.h"
#include <QtMath>
#include <QList>

namespace RadioSources {

namespace {
constexpr double Y = 365.25;   // days per year

// Half-lives (days) and D-values (TBq, IAEA EPR-D-VALUES 2006) of the
// radionuclides usually found in sealed sources.
const QList<Nuclide> &table() {
    static const QList<Nuclide> t = {
        {"Am-241", 432.6 * Y, 0.06},   {"Am-241/Be", 432.6 * Y, 0.06}, {"Au-198", 2.695, 0.2},
        {"Ba-133", 10.55 * Y, 0.2},    {"C-14", 5730 * Y, 50},         {"Cd-109", 461.4, 20},
        {"Cf-252", 2.645 * Y, 0.02},   {"Cm-244", 18.1 * Y, 0.05},     {"Co-57", 271.7, 0.7},
        {"Co-60", 5.271 * Y, 0.03},    {"Cs-134", 2.065 * Y, 0.04},    {"Cs-137", 30.08 * Y, 0.1},
        {"Eu-152", 13.54 * Y, 0.06},   {"F-18", 109.8 / 1440.0, 0.06}, {"Fe-55", 2.737 * Y, 800},
        {"Gd-153", 240.4, 1},          {"Ge-68", 271.0, 0.7},          {"H-3", 12.32 * Y, 2000},
        {"I-125", 59.4, 0.2},          {"I-131", 8.02, 0.2},           {"Ir-192", 73.83, 0.08},
        {"Kr-85", 10.76 * Y, 30},      {"Mo-99", 2.749, 0.3},          {"Ni-63", 101.2 * Y, 60},
        {"P-32", 14.27, 10},           {"Pd-103", 16.99, 90},          {"Pm-147", 2.62 * Y, 40},
        {"Po-210", 138.4, 0.06},       {"Pu-238", 87.7 * Y, 0.06},     {"Pu-239/Be", 24110 * Y, 0.06},
        {"Ra-226", 1600 * Y, 0.04},    {"Ru-106", 371.8, 0.3},         {"Se-75", 119.8, 0.2},
        {"Sr-90", 28.79 * Y, 1},       {"Tc-99m", 6.01 / 24.0, 0.7},   {"Tl-204", 3.78 * Y, 20},
        {"Tm-170", 128.6, 20},         {"Yb-169", 32.0, 0.3},
    };
    return t;
}

QString key(QString s) {
    s = s.trimmed().toLower();
    const int sp = s.indexOf(' ');
    if (sp > 0) s = s.left(sp);            // "Co-60 (cobalt)" -> "co-60"
    s.remove('-');
    return s;
}
}

QStringList nuclideNames() {
    QStringList out;
    for (const Nuclide &n : table()) out << n.name;
    return out;
}

bool nuclide(const QString &name, Nuclide *out) {
    const QString k = key(name);
    if (k.isEmpty()) return false;
    for (const Nuclide &n : table()) {
        if (key(n.name) != k) continue;
        if (out) *out = n;
        return true;
    }
    return false;
}

QStringList activityUnits() { return {"GBq", "TBq", "MBq", "kBq", "Bq", "Ci", "mCi"}; }

double toBq(double value, const QString &unit) {
    const QString u = unit.trimmed();
    if (u == "Bq")  return value;
    if (u == "kBq") return value * 1e3;
    if (u == "MBq") return value * 1e6;
    if (u == "GBq") return value * 1e9;
    if (u == "TBq") return value * 1e12;
    if (u == "Ci")  return value * 3.7e10;
    if (u == "mCi") return value * 3.7e7;
    return 0;
}

QString formatBq(double bq) {
    if (bq <= 0) return QStringLiteral("0 Bq");
    const struct { double f; const char *u; } steps[] = {{1e12, "TBq"}, {1e9, "GBq"}, {1e6, "MBq"}, {1e3, "kBq"}};
    for (const auto &s : steps)
        if (bq >= s.f) return QString("%1 %2").arg(bq / s.f, 0, 'g', 3).arg(s.u);
    return QString("%1 Bq").arg(bq, 0, 'g', 3);
}

double decayed(double bq, const QString &nuclideName, const QDate &reference, const QDate &when) {
    Nuclide n;
    if (bq <= 0 || !nuclide(nuclideName, &n) || !reference.isValid() || !when.isValid()) return bq;
    const double days = reference.daysTo(when);
    return bq * qPow(0.5, days / n.halfLifeDays);
}

double aOverD(double bq, const QString &nuclideName) {
    Nuclide n;
    if (!nuclide(nuclideName, &n) || n.dValueTBq <= 0) return -1;
    return (bq / 1e12) / n.dValueTBq;
}

int category(double ad) {
    if (ad < 0) return 0;
    if (ad >= 1000) return 1;
    if (ad >= 10) return 2;
    if (ad >= 1) return 3;
    if (ad >= 0.01) return 4;
    return 5;
}

QString categoryText(int c) { return c > 0 ? QString("Category %1").arg(c) : QStringLiteral("—"); }

QString importExportRequirement(int c) {
    if (c == 1) return QStringLiteral("Consent of the importing State and notification at least 7 days before shipment");
    if (c == 2) return QStringLiteral("Notification to the importing State at least 7 days before shipment");
    if (c >= 3) return QStringLiteral("National authorization only (no Code of Conduct consent or notification)");
    return QStringLiteral("Unknown radionuclide: check the category by hand");
}

} // namespace RadioSources

# AIR — Atom Inventory Record

**AIR** is a cross-platform desktop application for **Nuclear Material Accounting and Control (NMAC)**. It is built in C++ with the Qt framework. It keeps the State's nuclear material records, prepares the reports and declarations required under its safeguards agreements with the IAEA, and shows what is due and when.

AIR is organised around the three safeguards instruments a State may have in force:

| Menu | Instrument | Legal basis |
|---|---|---|
| **SQP** | Small Quantities Protocol | INFCIRC/153 para. 37; GOV/INF/276/Mod.1 |
| **CSA** | Comprehensive Safeguards Agreement | INFCIRC/153 (Corrected), Subsidiary Arrangements Code 10 |
| **AP** | Additional Protocol | INFCIRC/540 (Corrected) |

---

## Operations

### 1. Small Quantities Protocol (SQP)
| Page | Purpose |
|---|---|
| 1.1 SQP Eligibility Monitor | Checks holdings against the para. 37 limits: 1 effective kg of special fissionable material, 10 t natural U and DU above 0.5 %, 20 t DU at or below 0.5 %, 20 t thorium. It also checks the facility condition, and flags utilisation of 80 % or more. |
| 1.2 Initial Report | One-time declaration of all nuclear material, by location |
| 1.3 Annual Inventory Change Report | Yearly changes, or a nil statement |
| 1.4 Facility Decision Notification | Decision to construct or authorise a facility |
| 1.5 Exempted Material Register | Material exempted under paras. 36–37, and de-exemptions |

### 2. Comprehensive Safeguards Agreement (CSA)
| Page | Purpose |
|---|---|
| 2.1 Facility & MBA/KMP Setup | Registers of facilities and LOFs, material balance areas and key measurement points. These feed every MBA/KMP list in AIR. |
| 2.2 Design Information Questionnaire | DIQ submissions, updates and DIV |
| 2.3 Inventory Change Report (ICR) | Receipts, shipments, losses and other changes. Increase and decrease codes post to the correct side automatically. |
| 2.4 Physical Inventory Listing (PIL/LII) | Item list for each MBA, including thorium |
| 2.5 Material Balance Report (MBR) | Material balance entries with automatic MUF evaluation (book inventory against PE) |
| 2.6 Nuclear Losses & Special Reports | Nuclear loss items, and para. 68 special reports |
| 2.7 Shipper/Receiver Differences | Difference, percentage and significance (more than 3σ) |
| 2.8 International Transfer Notifications | Imports and exports, with the one-effective-kilogram check (para. 104) |
| 2.9 General Ledger | Chronological accountancy record with running balance |

### 3. Additional Protocol (AP)
| Page | Article |
|---|---|
| 3.1 Fuel-Cycle R&D | 2.a.(i), 2.a.(ii), 2.b.(i) |
| 3.2 Site Description | 2.a.(iii) |
| 3.3 Annex I Manufacturing | 2.a.(iv) |
| 3.4 Mines and Concentration Plants | 2.a.(v) |
| 3.5 Source Material | 2.a.(vi) |
| 3.6 Exempted and Terminated Material | 2.a.(vii) |
| 3.7 Intermediate and High-Level Waste | 2.a.(viii), 3.e (declared 180 days before processing) |
| 3.8 Annex II Exports | 2.a.(ix), 3.d (quarterly, within 60 days) |
| 3.9 Ten-Year Fuel-Cycle Plans | 2.a.(x) |
| 3.10 Complementary Access Log | Arts. 4–6 |
| 3.11 Declaration Calendar | Every deadline that applies to the State: AP initial and annual (15 May) declarations, quarterly Annex II reports, waste notices, monthly ICRs, the SQP annual report, special reports and transfer notifications. Each is shown as submitted, due soon or overdue. |

### Shared functions
- **Home dashboard**: data-integrity status, upcoming declarations, the agreements in force, and previews of the ledger and the MBR.
- **Material codes** (Code 10), and **PDF / CSV export** of every register and report.
- **Audit Trail**: every sign-in, change, deletion, export and refused action.
- **Administration**: user management, backup and restore, and System Settings (State, safeguards authority, default facility, agreements in force).

---

## Roles

| Role | Access |
|---|---|
| **Admin** | Everything: all records, users and roles, backup/restore, System Settings |
| **Operator** | Read-write: creates, edits and deletes records and prepares reports. Deletions need the user's password again. |
| **Inspector** | Read-only: views all records and the audit trail, and exports reports |

Permissions are enforced in the user interface and again in the database layer. A refused write is recorded in the audit trail.

## Security
- **Re-authentication**: deleting records, restoring backups, changing roles and resetting passwords require the user's own password.
- **Tamper evidence**: every record carries a SHA-256 signature, and the audit trail is a SHA-256 hash chain. Any change made outside AIR is flagged in red on the Home dashboard and in the registers.
- **Passwords** are stored salted and hashed (iterated SHA-256). They must be at least 8 characters long and contain an upper-case letter, a lower-case letter, a digit and a symbol.
- **Sign-in protection**: a CAPTCHA appears after 3 failed attempts, and the account is locked for 5 minutes after 5.
- **Offline**: no network connection is needed. All data stays on the local machine.

---

## Installation

**macOS (.dmg)**: open `AIR-Mac.dmg` and drag AIR into Applications. On first launch, right-click the app and choose **Open**.

**Windows (.zip)**: extract `AIR-Windows.zip` and run `AIR.exe`. If SmartScreen appears, choose **More info → Run anyway**; the app is not yet code-signed.

**Linux (.AppImage)**:
```bash
chmod +x AIR-Linux.AppImage
```
```bash
./AIR-Linux.AppImage
```

### First launch
1. Sign in as `admin` with password `Admin@123`. AIR requires you to choose a new password before it continues.
2. Open **Administration → System Settings**. Set the State, the safeguards authority and the default facility. Select the agreements in force: CSA, or CSA with SQP; whether the AP is in force; and its entry-into-force date.
3. Under **CSA → 2.1**, register your facilities, MBAs and KMPs.
4. Under **Administration → User Management**, create an account for each Operator and Inspector.

Data is stored in `Documents/air_inventory.db`, and user accounts in `Documents/air_users.db`. Use **Administration → Backup & Restore** for regular backups.

---

## Building from source
Requires Qt 5.15 or Qt 6 (Widgets, Sql, PrintSupport, Svg) and a C++17 compiler.
```bash
qmake AIR.pro && make -j
```

## Documentation
The **AIR User Manual** (`docs/AIR-User-Manual.pdf`) and the reference texts INFCIRC/153 and Code 10 are bundled with the application. Open them from **Resources & Documentation** on the intro screen.

## Notice
AIR helps a State keep its records and prepare its declarations. Each report should be reviewed by the State or regional safeguards authority before it is submitted to the IAEA.

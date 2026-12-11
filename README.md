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
| 2.3 Inventory Change Report (ICR) | Receipts, shipments, losses and other changes. Increase and decrease codes post to the correct side automatically. Each line is carried into the GL, PIL, MBR and NLI (see below). |
| 2.4 Physical Inventory Listing (PIL/LII) | Item list for each MBA, including thorium. One item per batch in stock comes from the ICR; positions, material codes and burnup are added here. |
| 2.5 Material Balance Report (MBR) | Material balance entries with automatic MUF evaluation (book inventory against PE). The ICR totals for the reporting period and MBA are filled in. |
| 2.6 Nuclear Losses & Special Reports | Nuclear loss items (losses LN / LD / LA come from the ICR), and para. 68 special reports |
| 2.7 Shipper/Receiver Differences | Difference, percentage and significance (more than 3σ) |
| 2.8 International Transfer Notifications | Imports and exports, with the one-effective-kilogram check (para. 104) |
| 2.9 General Ledger | Chronological accountancy record with running balance. Every ICR line is posted automatically. |

**One entry, every report.** A line entered once in the ICR updates, at the same time:

| Report | What the ICR line provides |
|---|---|
| General Ledger (2.9) | One ledger line: date, reference (ICR report number / batch), code, transaction type from the code, weights and items |
| Physical Inventory Listing (2.4) | One item per batch with a positive balance: KMP, element code, and element, fissile and plutonium weights. The item leaves the list when the batch is used up. |
| Material Balance Report (2.5) | Totals per change code and element for the reporting period and MBA set on the MBR screen |
| Nuclear Loss Items (2.6) | One line for each loss (LN, LD, LA), with the U or Pu codes and weights |

Lines generated this way are shaded grey and can only be changed through the ICR, so the reports never disagree with it. What the ICR does not contain is entered as usual: opening balances, physical inventories (PB, PE), adjustments, item positions, material codes and burnup.

The CSA screens (ICR, PIL, MBR, NLI, GL) all have the same actions: **Add Record**, **Save Changes** (select a row first: it loads into the form), **Clear Form**, **Export PDF** and **Delete Selected**.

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
- **Home dashboard**, specific to each role: data-integrity status, upcoming declarations and agreement status. Admin, Inspector and CSA Operator see previews of the ledger and the MBR; SQP and AP Operators see an overview of their own registers.
- **Material codes** (Code 10), and **PDF / CSV export** of every register and report.
- **Audit Trail** (Admin only): every sign-in, change, deletion, export and refused action.
- **Administration**: user management, backup and restore, and System Settings (State, safeguards authority, default facility, agreements in force).

---

## Roles

| Role | Access |
|---|---|
| **Admin** | Everything: all agreements, users and roles, the Audit Trail, backup/restore, System Settings |
| **SQP Operator** | Read-write on the SQP pages (1.1–1.5) and SQP deadlines only |
| **CSA Operator** | Read-write on the CSA pages (2.1–2.9) and CSA deadlines only |
| **AP Operator** | Read-write on the AP pages (3.1–3.10) and AP deadlines only |
| **Inspector** | Read-only on all agreements; exports reports. No Audit Trail. |

An operator does not see the menus, deadlines or Home information of the other agreements. Changes and deletions need the user's password again. Permissions are enforced in the user interface and again in the database layer. A refused write is recorded in the audit trail. Accounts created by earlier versions with the role Operator become CSA Operators.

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
4. Under **Administration → User Management**, create an account for each operator (choose SQP, CSA or AP Operator) and Inspector.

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

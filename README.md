# AIR — Atom Inventory Record

**AIR** is a cross-platform desktop application for **Nuclear Material Accounting and Control (NMAC)**. It is built in C++ with the Qt framework. It keeps the State's nuclear material records, prepares the reports and declarations required under its safeguards agreements with the IAEA, and shows what is due and when.

AIR is organised around the three safeguards instruments a State may have in force, plus the national control of radioactive sources. Operators record their data and submit it to the regulatory body, which reviews it, completes what the IAEA format still needs, accepts or returns it, and records when it was sent to the IAEA. Report formats and time limits follow the IAEA guidance for States: *Services Series 21* (Guidance for States Implementing Comprehensive Safeguards Agreements and Additional Protocols) and *Services Series 22* (Safeguards Implementation Practices Guide for States with Small Quantities Protocols).

| Menu | Instrument | Legal basis |
|---|---|---|
| **SQP** | Small Quantities Protocol (original or modified text) | INFCIRC/153 paras. 34, 37, 62; GOV/INF/276/Mod.1 |
| **CSA** | Comprehensive Safeguards Agreement | INFCIRC/153 (Corrected), Subsidiary Arrangements Code 10 |
| **AP** | Additional Protocol | INFCIRC/540 (Corrected) |
| **Sources** | Radioactive sources (national register and controls) | IAEA GSR Part 3; Code of Conduct on the Safety and Security of Radioactive Sources and its Import/Export Guidance; RS-G-1.9 |
| **Regulatory Review** | The regulatory body's review of every submission | — |

---

## Operations

### 1. Small Quantities Protocol (SQP)
| Page | Purpose |
|---|---|
| 1.1 SQP Eligibility Monitor | Checks holdings against the para. 37 limits: 1 effective kg of special fissionable material, 10 t natural U and DU above 0.5 %, 20 t DU at or below 0.5 %, 20 t thorium. It also checks the facility condition and imports above one effective kilogram, and flags utilisation of 80 % or more. When the limits are exceeded it explains the next steps (rescission, initial report within 30 days). |
| 1.2 Report on Nuclear Material | The IAEA form for the initial report and its updates (SVS-22 Appendix 2): entry no., general description and use, number of items, type of material, element code, weight of element in kg or g, enrichment, isotope and comments, one page per location. Choose a compound (UO2, U3O8, ThO2, uranyl nitrate …) and AIR calculates the element weight. For updates, mark lines Added, Changed or Deleted with a comment. **IAEA Form (PDF)** prints Part 1 (State and SRA) and Part 2 (one page per location, deleted lines struck through, changed lines shaded). |
| 1.3 Inventory Changes and Annual Update | Every change during the year (received, imported, consumed, discarded, discovered, exported …), or a no-change statement, with the date the annual update is due |
| 1.4 Export and Import Reports | The IAEA export/import form (SVS-22 Appendix 3): dates, destination or origin, transit States, chemical composition, category code, contained element, batch/lot and shipping containers. AIR says whether each transfer must be reported (34(c) material always; pre-34(c) unless non-nuclear; exports to a nuclear-weapon State voluntary) and whether advance notification is needed (more than one effective kilogram, counting shipments within three months). **IAEA Form (PDF)** prints the report. |
| 1.5 Facility Decisions and Design Information | Modified SQP: the decision to construct or authorise a facility. Original SQP: design information 180 days before material is introduced. Due dates are calculated. |
| 1.6 Exemption Requests and Exempted Material | Requests under paras. 36–37, de-exemption (before export or processing), and whether the material must be declared under AP Art. 2.a.(vii) |
| 1.7 Location Information (LOFs) | Coordinates, addresses, owner/operator, use and accountancy procedures for each location; next update due (annually, 30 days after a change, 180 days before a new location receives material). Addresses are used on the IAEA form. |
| 1.8 Special Reports (Loss or Seizure) | Loss, seizure, change in containment or delay in transfer, with the 72-hour check and the ITDB reference |
| 1.9 IAEA Communications and Responses | IAEA letters and requests with the response each needs (e.g. 30 days for amplifications, inspector designations; none for para. 90 statements) |

### 2. Comprehensive Safeguards Agreement (CSA)
| Page | Purpose |
|---|---|
| 2.1 Facility & MBA/KMP Setup | Registers of facilities and LOFs (with the date design or LOF information is due, and LOF changes within 30 days), material balance areas and key measurement points. These feed every MBA/KMP list in AIR. |
| 2.2 Design Information (DIQ) | Design information by Subsidiary Arrangements code 3.1.1–3.1.8 (existing facilities within 60 days, DIQ 180 days before construction and before first receipt of material, changes) with the due date, and DIV |
| 2.3 Inventory Change Document (ICD) | The facility's record of receipts, shipments, losses and other changes. Increase and decrease codes post to the correct side automatically. Each line is carried into the GL, PIL, MBR and NLI (see below), and into the regulator's ICR (R.1). |
| 2.4 Physical Inventory Listing (PIL/LII) | Item list for each MBA, including thorium. One item per batch in stock comes from the ICD; positions, material codes and burnup are added here. Each item carries its MBA, so it goes to the PIR of that MBA. |
| 2.5 Material Balance Report (MBR) | Material balance entries with automatic MUF evaluation (book inventory against PE). The ICD totals for the reporting period and MBA are filled in. Each entry keeps the MBA and period it was entered for. |
| 2.6 Nuclear Losses & Special Reports | Nuclear loss items (losses LN / LD / LA come from the ICD), and para. 68 / 97 special reports with the 72-hour check |
| 2.7 Shipper/Receiver Differences | Difference, percentage and significance (more than 3σ) |
| 2.8 International Transfer Notifications | Paras. 92–95: one effective kilogram, counting shipments to or from the same State within three months; exports notified two weeks before preparation for shipping, imports before responsibility passes; recipient confirmation within three months for exports to a nuclear-weapon State |
| 2.9 General Ledger | Chronological accountancy record with running balance. Every ICD line is posted automatically. |
| 2.10 IAEA Communications and Responses | Requests for amplification (30 days), designations, visas, inspection notices, book inventory statements and para. 90 statements |

**One entry, every report.** A line entered once in the ICD updates, at the same time:

| Report | What the ICD line provides |
|---|---|
| General Ledger (2.9) | One ledger line: date, reference (ICD report number / batch), code, transaction type from the code, weights and items |
| Physical Inventory Listing (2.4) | One item per batch with a positive balance: KMP, element code, and element, fissile and plutonium weights. The item leaves the list when the batch is used up. |
| Material Balance Report (2.5) | Totals per change code and element for the reporting period and MBA set on the MBR screen |
| Nuclear Loss Items (2.6) | One line for each loss (LN, LD, LA), with the U or Pu codes and weights |
| Regulator's ICR, PIR and MBR (R.1–R.3) | The State's Code 10 reports for the MBA, built from the ICD, PIL and MBR (see below) |

Lines generated this way are shaded grey and can only be changed through the ICD, so the reports never disagree with it. What the ICD does not contain is entered as usual: opening balances, physical inventories (PB, PE), adjustments, item positions, material codes and burnup.

**Checks on every movement.** AIR checks each ICD line before it is recorded, and the database applies the same rules:

| Refused (the line could not be reported) | Warned (the operator corrects it or records it anyway) |
|---|---|
| Shipping, losing or exempting more of a batch than the MBA holds on that date, or a batch never received | Element and enrichment that do not match (E must be above 0.711% U-235, D below it; N at 0.711%) |
| A change that would leave a later shipment of the batch without stock (also when a receipt is reduced or deleted) | Enriched uranium without its U-235 weight; a batch recorded before with another element |
| A date in the future | RF/SF with a partner MBA of the State (use RD/SD), RD/SD with an external partner (use RF/SF) |
| The same MBA as shipper and receiver | RF/SF above one effective kilogram without an international transfer notification (2.8) within a month |

While typing, the form shows the batch's stock in each MBA and the enrichment of the line. A known batch fills in its element, form and KMP. Stock is kept per batch **and** MBA: after a domestic shipment (SD) to another registered MBA of the facility, AIR offers to record the matching receipt (RD) there, and corrects it with the shipment. The PIL then lists the batch in both MBAs.

**Lines with the regulator.** ICD lines, PIL items and MBR entries are locked while their submission is reviewed. A line already sent to the IAEA cannot be deleted; a change to it is a **correction**, which goes to the regulatory body with the next submission (whatever its date) marked with the submission and IAEA reference it corrects. On the regulator's computer the corrected line replaces the copy imported before. The ICD table shows the review state of every line.

The CSA screens (ICD, PIL, MBR, NLI, GL) all have the same actions: **Add Record**, **Save Changes** (select a row first: it loads into the form), **Clear Form**, **Export PDF** and **Delete Selected**.

**Facility and regulator.** The facility operator keeps the *documents* — the Inventory Change Document (ICD) and the Physical Inventory Listing (PIL). The State's regulatory body sends the *reports* to the IAEA — the Inventory Change Report (ICR), the Physical Inventory Report (PIR) and the Material Balance Report (MBR). In AIR the regulator's reports are part of the CSA menu and are seen by the State Safeguards Inspector and the Admin:

| Page | Code 10 form | Where the lines come from |
|---|---|---|
| R.1 Inventory Change Report (ICR) | FORM R.01.1/c (QCVS) | The ICD lines of the MBA dated in the period: date (YYMMDD), from/to MBA or State, type of change, KMP, batch, items, material description, element, weight and unit, fissile weight (uranium only), isotope code and measurement basis |
| R.2 Physical Inventory Report (PIR) | FORM R.02/c (QCVS) — Physical Inventory Listing | The PIL items of the MBA: KMP, batch, items, material description, element, weight and unit, fissile weight and isotope code |
| R.3 Material Balance Report (MBR) | FORM R.03 (QCVS) | For each element: PB, PE and any other line the operator entered in the MBR for the MBA and a period with the same start; what was not entered is worked out — PB from the ICD before the period, the changes per code from the ICD, BA as the book balance, PE from the PIL and MF = PE − BA |

Each form follows the IAEA Code 10 format: header block (country, facility, MBA, period or date, report number, page, signature), report-type row, the column headings in the order of the form (vertical for the one-character fields), card-column numbers and the line-type digit on every line (2 for the ICR, 5 for the PIR, 7 for the MBR). The page is laid out for clear reading and printing: one type size for all headings and one for all entries, every column wide enough for its entries, and a clean grid on A4 landscape. Weights follow Code 10 units: grams for enriched uranium and plutonium, kilograms for natural and depleted uranium and thorium.

Choose the MBA, the period (or the inventory date) and the report number. The lines follow the operator's records and are updated as soon as the operator adds, changes or deletes a line in the ICD, PIL or MBR, and every time the page is opened:

- **The report opens on the operator's data.** The ICR opens on the MBA of the latest ICD line (unless the MBA chosen last still has data) and on a period covering every ICD line of that MBA, so no line the operator entered is left out; narrow the period to a month as needed, and **All ICD Lines** goes back to every line. The MBR opens on the period of the operator's latest MBR for the MBA; **Operator's MBR Period** goes back to it. The note under the controls says when the operator has lines outside the period chosen.
- **Records go to the right MBA.** ICD lines, PIL items and MBR entries carry the MBA (and the MBR entries the reporting period) shown on the operator's screen. When the ICD names no MBA of the facility (for instance a receipt entered before any MBA was registered, with the defaults *EXT (External)*), the line goes to the facility side of the transfer (To MBA for a receipt, From MBA for a shipment), else to the facility's only registered MBA; lines saved that way by earlier versions are reported under that MBA too. *EXT (External)* is never offered as a report MBA, and MBA codes match whatever their case.
- **Zoom** shows the form to fit the width or at 75–150 %; when the form is wider than the window it scrolls sideways. The page itself scrolls up and down, so the controls never make the window wider than the screen.

**Sign Report** (password required) puts the inspector's name in the signature box. The signature is held against the report's content: if the operator changes a line afterwards, the signature is shown as void until the report is signed again. **Export PDF** writes every page on A4 landscape.

**Home page: display only.** The ICR, PIR and MBR tabs on the Home page of the State Safeguards Inspector and the Admin show the reports as they stand: the lines sent automatically from the operator's ICD, PIL and MBR and the lines corrected or added by the inspector. They can be browsed (MBA, period, zoom, pages) and exported to PDF, but lines are corrected, added and the report signed only on the CSA pages R.1–R.3.

**Correcting a report (State Safeguards Inspector, CSA ▸ R.1–R.3).** Below each form is the list of its lines, with where each one comes from (ICD line, PIL item, MBR entry or worked out), and a form for one line with **Add Record**, **Save Changes**, **Clear Form**, **Restore Operator Line** and **Delete Selected**:

- Select a line to load it into the form. **Save Changes** (password required) keeps the corrected values on the report; the operator's record is not changed.
- **Add Record** adds a line the operator did not record; it is placed in reporting order and numbered.
- **Delete Selected** leaves an operator's line out of the report (it stays in the list, struck through) or removes a line the inspector added. **Restore Operator Line** undoes a correction or a deletion.
- The form helps: the element sets the unit (g or kg) and isotope code G; a receipt sets measurement basis N; dates must be YYMMDD and weights numbers.
- Corrected and added lines are shaded green. If the operator changes a line after it was corrected, the line is marked in orange, with the operator's new values, so the inspector can keep the correction or restore the line. Every correction is signed, logged in the audit trail and voids the report's signature until it is signed again.

### 3. Additional Protocol (AP)
| Page | Article |
|---|---|
| 3.1 Fuel-Cycle R&D | 2.a.(i), 2.a.(ii), 2.b.(i) — one entry per organisation and location, including abroad |
| 3.2 Site Declarations | 2.a.(iii) — every building with use, contents, floors, floor area, map reference and change since the last declaration |
| 3.3 Annex I Manufacturing | 2.a.(iv) — scale as previous 12 months' production or capacity and utilisation; final declaration when an activity stops |
| 3.4 Mines and Concentration Plants | 2.a.(v) — capacity (zero for closed mines), State production; individual production within 60 days of a request |
| 3.5 Pre-34(c) Source Material | 2.a.(vi)(a)–(c) — AIR decides if each line is declarable: more than 10 t U / 20 t Th at a location, more than 1 t when the State total exceeds that, and exports or imports adding up over the year |
| 3.6 Exempted Material | 2.a.(vii) — para. 37 material, and para. 36(b) material not in end-use form above the para. 37 quantities |
| 3.7 Intermediate and High-Level Waste | 2.a.(viii), 3.e (declared 180 days before processing) |
| 3.8 Annex II Equipment and Material | 2.a.(ix), 3.d (quarterly, within 60 days); import confirmations within 60 days of a request |
| 3.9 Ten-Year Fuel-Cycle Plans | 2.a.(x) — from exploration to feasibility study, approved, cancelled |
| 3.14 Functionally Related Activities | 2.b.(ii) — on a specific IAEA request: activities, and who carries them out, at locations outside a site that the IAEA considers might be functionally related to it |
| 3.10 Complementary Access Log | Arts. 4–6 — 24-hour or 2-hour notice checked |
| 3.11 IAEA Communications and Responses | Art. 2.c and 4.d letters, complementary access notices, requests, visas and designations |
| 3.12 Declaration Checklist | Every article answered (updated information, no change, nothing to declare); AIR compares the answer with the register lines for the year |
| 3.13 Declaration Calendar | Every deadline that applies to the State: initial reports (30 days after the month of entry into force), design and LOF information, AP initial and annual (15 May) declarations, quarterly Annex II reports, waste notices, monthly ICRs, the MBR (30 days after the physical inventory), SQP annual updates and export/import reports, special reports (72 hours), transfer notifications and replies to the IAEA. Each is shown as submitted, due soon or overdue. |

### 4. Radioactive Sources
Radioactive sources are not nuclear material under the safeguards agreements; they are controlled by the national regulatory body. The **Sources** menu is used by licensees (role *Source Licensee*) and reviewed by the regulatory body.

| Page | Content |
|---|---|
| 4.1 Licences and Authorizations | Licensee, licence number, practice, highest category authorized, sites, radiation protection officer, validity; licences expiring within 60 days are flagged |
| 4.2 Sealed Source Register | One line per source: serial, radionuclide, activity and reference date, device, practice, licensee, location, status. AIR decays the activity to today, works out A/D with the radionuclide's D-value (IAEA EPR-D-VALUES 2006), the IAEA category 1–5 (RS-G-1.9) and the security level A/B/C (NSS 11) |
| 4.3 Source Movements | Receipts, transfers, imports, exports, returns to the supplier, moves between sites, disused sources, central storage and disposal. Pick the source from the register: AIR fills the radionuclide, the activity decayed to the date and the holder, and **updates the register** when the movement is saved (new holder and site, or exported, returned, disused, in storage, disposed). A source received or imported that is not yet registered is added. AIR warns about a source not in the register or already gone, another radionuclide or holder than registered, and a Category 1–2 import or export without its 4.4 record (same State and radionuclide, shipment within 14 days) or whose 4.4 record lacks the consent or the 7-day notice |
| 4.4 Import and Export Notifications | Code of Conduct Guidance: Category 1 — consent of the importing State and notification at least 7 days before shipment; Category 2 — notification at least 7 days before; AIR checks the dates |
| 4.5 Lost, Stolen, Found or Damaged Sources | The event, the source, when it was reported to the regulatory body (flagged when not at once), police reference, international notification (IAEA USIE / ITDB), recovery |
| 4.6 Annual Source Inventory | Each licensee's yearly physical check, compared with the sources it holds in the register |
| 4.7 Regulatory Communications | Inspection findings, requests, notices and applications, with response dates |

D-values and half-lives are built in for 38 radionuclides commonly found in sealed sources. Check them against the current IAEA publication before relying on a category.

### 5. Submissions and the regulatory review
- **Submit to Regulator** on every SQP, CSA, AP and Sources page sends the lines not yet with the regulatory body (new, returned or changed since). AIR lists what the IAEA format still lacks in each line (required fields and the page's own checks) before sending. The CSA operator submits the **ICD, PIL and MBR** of an MBA for a period from *CSA ▸ Submissions to the Regulator*.
- While a submission is *Submitted* or *Under review*, its lines are locked: they can be changed again once it is accepted or returned.
- **Regulatory Review** (State Safeguards Inspector, Admin) lists every submission with what is still missing. The inspector opens one, double-clicks a cell to complete or correct it — the addition is kept apart from the operator's value and shaded green — and then **returns** it with comments or **accepts** it, and later **marks it sent to the IAEA** with the date and reference. Every step needs the inspector's password and is written to the audit trail.
- Each operator page shows the review status of every line (*Not submitted, Submitted, Under review, Returned, Accepted, Sent to IAEA*, and "changed since" when a line was edited after it was sent). Operators follow their submissions and the regulator's comments under *Submissions to the Regulator* in their menu; the Home page shows what was returned and what is waiting.
- **Operators and the regulatory body on different computers** exchange files (.airx). The operator uses *Save Exchange File*; the regulatory body uses *Import Submission File*, reviews, and uses *Save Decision File*; the operator uses *Import Decision File*. Files are sealed with HMAC-SHA256 using the exchange key set in *System Settings ▸ Data Exchange* (the same key on every computer): a file changed on the way, or sealed with another key, is refused. An imported CSA submission also feeds the regulator's ICR, PIR and MBR (R.1–R.3).
- An accepted submission can be exported as a PDF report (with the regulator's completions marked) and, for pages with an IAEA form, in the layout of that form.
- **Electronic formats for the IAEA:** AIR prints the reports in the IAEA layouts (PDF). Files for electronic submission (the Code 10 electronic format accepted through the IAEA State Declarations Portal, and AP declarations for the IAEA Protocol Reporter) will be added once the IAEA's specifications for them are available to the project.

### Shared functions
- **Home dashboard**, specific to each role: data-integrity status, upcoming declarations and agreement status. The State Safeguards Inspector and the Admin see the regulator's ICR, PIR and MBR (display only; editing and signing are on CSA ▸ R.1–R.3); the CSA Operator sees the facility's ICD, PIL and MBR; the Inspector sees previews of the ledger and the MBR; SQP and AP Operators see an overview of their own registers.
- **Material codes** (Code 10), and **PDF / CSV export** of every register and report.
- **Tables** size their columns to the entries and headings: they fill the width when there is room and scroll sideways when there is not, so no column is cut off.
- **Every page scrolls** up and down (and sideways when needed), and the window opens to fit the screen, so no part of a page is out of reach on a small screen. The mouse wheel over a dropdown or number box scrolls the page rather than changing the value; click the box first to change it with the wheel.
- **Audit Trail** (Admin only): every sign-in, change, deletion, export and refused action.
- **Administration**: user management, backup and restore, and System Settings (State, safeguards authority and its contact details for Part 1 of IAEA reports, default facility, agreements in force — CSA, modified SQP or original SQP — and entry-into-force dates, and the data-exchange key).

---

## Roles

| Role | Access |
|---|---|
| **Admin** | Everything: all agreements, users and roles, the Audit Trail, backup/restore, System Settings |
| **SQP Operator** | Read-write on the SQP pages (1.1–1.9) and SQP deadlines only |
| **CSA Operator** | The facility operator: read-write on the CSA pages (2.1–2.10) and CSA deadlines only |
| **AP Operator** | Read-write on the AP pages (3.1–3.14) and AP deadlines only |
| **Source Licensee** | Read-write on the Radioactive Sources pages (4.1–4.7) only; submits them to the regulatory body |
| **Inspector** | Read-only on all agreements; exports reports. No Audit Trail. |
| **State Safeguards Inspector (SSI)** | The regulatory body: **Regulatory Review** of every operator's and licensee's submission (complete, return, accept, mark sent to the IAEA, exchange files), and the State's ICR, PIR and MBR (R.1–R.3), built from the facilities' records; corrects, adds or leaves out report lines, signs and exports them. Cannot change operator data. If MBAs are assigned to the account, only those MBAs are offered in R.1–R.3. No Audit Trail or Administration. |

An operator does not see the menus, deadlines or Home information of the other agreements. Changes and deletions need the user's password again. Permissions are enforced in the user interface and again in the database layer. A refused write is recorded in the audit trail. Accounts created by earlier versions with the role Operator become CSA Operators.

## Security
- **Re-authentication**: deleting records, restoring backups, changing roles and resetting passwords require the user's own password.
- **Tamper evidence**: every record carries a SHA-256 signature, and the audit trail is a SHA-256 hash chain. Any change made outside AIR is flagged in red on the Home dashboard and in the registers.
- **Passwords** are stored salted and hashed (iterated SHA-256). They must be at least 8 characters long and contain an upper-case letter, a lower-case letter, a digit and a symbol.
- **Sign-in protection**: a CAPTCHA appears after 3 failed attempts, and the account is locked for 5 minutes after 5.
- **Offline**: no network connection is needed. All data stays on the local machine; operators and the regulatory body exchange sealed files.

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
2. Open **Administration → System Settings**. Set the State, the safeguards authority and the default facility. Enter the SRA contact details used on IAEA forms. Select the agreements in force: CSA, CSA with the modified SQP, or CSA with the original SQP, and the entry-into-force date; whether the AP is in force, and its entry-into-force date.
3. Under **CSA → 2.1**, register your facilities, MBAs and KMPs.
4. Under **Administration → User Management**, create an account for each operator (choose SQP, CSA or AP Operator) and Inspector.

Data is stored in `Documents/air_inventory.db`, and user accounts in `Documents/air_users.db`. Use **Administration → Backup & Restore** for regular backups.

---

## Building from source
Requires Qt 5.15 or Qt 6 (Widgets, Sql, PrintSupport, Svg) and a C++17 compiler.
```bash
qmake AIR.pro && make -j
```

## Releases
Each version is published under **Releases** on GitHub with three downloads: `AIR-Linux.AppImage`, `AIR-Mac.dmg` and `AIR-Windows.zip`. Releases are published automatically: when a merge into `main` raises the version, the release workflow (`.github/workflows/release.yml`) builds the three downloads and publishes release `vX.Y.Z` with its tag, in about 15–20 minutes (progress under **Actions → Publish AIR NMAC System Release**).

- **Raising the version:** change `VERSION` in `AIR.pro`, the application version in `src/main.cpp` and `VERSION` in `.github/workflows/build.yml` together; the release is named after `AIR.pro`.
- A merge that keeps an already released version publishes nothing.
- By hand: push a tag `vX.Y.Z`, or run the workflow from **Actions → Publish AIR NMAC System Release → Run workflow** on `main`.
- If a build fails, the release is held back; after fixing the cause, use **Re-run failed jobs** on that run.
- Updating keeps the records and accounts (they are in `Documents`); make a backup first.

## Documentation
The **AIR User Manual** (`docs/AIR-User-Manual.pdf`) and the reference texts INFCIRC/153 and Code 10 are bundled with the application. Open them from **Resources & Documentation** on the intro screen.

## Notice
AIR helps a State keep its records and prepare its declarations. Each report should be reviewed by the State or regional safeguards authority before it is submitted to the IAEA.

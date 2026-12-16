# Hospital Emergency Room & Triage Flow Simulator

Data Structures and Algorithms course project, project 1: a discrete-event
simulation of a hospital emergency room, written in C++17.

One timestep is one minute of ER operation. Patients arrive with an acuity level
(ESI 1 to 5) and a clinical zone. They are triaged by a nurse, wait for a bay,
are treated by a physician, may go for diagnostics while holding their bay, and
either go home or leave without being seen. Every waiting patient is re-scored
every minute, so the longest waiter climbs the queue.

One file, one g++ line, and only what the nine lectures cover: arrays made with
`new[]` and released with `delete[]`, structs and classes, functions and
references, a linked list, a circular queue, a priority queue kept as an ordered
array, hashing with separate chaining, and selection sort. No templates, no STL
containers, no smart pointers, no heap.

## Step 1: get a compiler (Windows)

If `g++ --version` already works, skip to step 2.

If it does not, install MinGW-w64 g++ with MSYS2:

1. Install MSYS2 from https://www.msys2.org (the installer is on that page).
   In a terminal you can also run: `winget install -e --id MSYS2.MSYS2`
2. Open **MSYS2 UCRT64** from the Start menu and run:

       pacman -S --needed base-devel mingw-w64-ucrt-x86_64-gcc

3. Add the compiler to your PATH: open Start, search "environment variables",
   choose *Edit the system environment variables* > *Environment Variables*, pick
   `Path` > *Edit* > *New*, and add:

       C:\msys64\ucrt64\bin

4. Close every terminal, open a new one, and check `g++ --version`.

No installer wanted? Download the WinLibs build from https://winlibs.com, unzip
it, and add its `bin` folder to PATH the same way.

## Step 2: build it

    g++ -std=c++17 -O2 -o er_sim main.cpp

On Windows the compiler writes `er_sim.exe`. `make` does the same if you have it.

## Step 3: run it

Silent mode: runs the whole simulation and writes the patient records plus the
KPI summary to `output.txt`.

    ./er_sim sample_input.txt

Interactive mode: one snapshot per minute (bays, waiting queues with their
priority scores, clinicians, and what happened that minute), waiting for Enter.

    ./er_sim sample_input.txt --interactive

On Windows use `.\er_sim.exe`. In VS Code: open this folder, Terminal > New
Terminal, then the two commands above.

## The input format

    N_Resus N_Acute N_FastTrack N_Nurses N_Physicians
    EscalationThreshold BreakInterval BreakDuration
    M
    <M event lines>

    A TS PID ESI Zone MaxWait TD      a patient arrives
    D TS PID TestDuration             a patient needs diagnostics
    L TS PID                          a patient leaves without being seen

`sample_input.txt` is the sample from the project description.

## What the sample produces

    14 103 4 4 2 10 Discharged
    20 101 3 1 2 19 Discharged
    22 102 1 2 0 20 Discharged
    27 104 2 10 2 17 Discharged

    === SUMMARY ===
    Patients: 4  (ESI 1: 1, ESI 2: 1, ESI 3: 1, ESI 4: 1, ESI 5: 0)
    Discharged: 4, Left_LWBS: 0
    Waiting time: average 1.5, by ESI 1: 0.0, 2: 2.0, 3: 2.0, 4: 2.0, 5: -
    Service time: average 16.5
    Bay utilization: RESUS 37.0%, ACUTE 29.6%, FAST 9.9%, overall 24.7%
    Clinician utilization: nurses 11.1%, physicians 55.6%
    Escalated: 0 patient(s), LWBS rate 0.0%

Each record is `DT PID ESI AT WT ST Status`, sorted by departure time.

## The walkthrough, checked by hand

- Minute 1: patient 101 (ESI 3, ACUTE) arrives and nurse 1 starts the triage
  assessment. Triage takes 2 minutes.
- Minute 2: patient 102 (ESI 1, RESUS) arrives. ESI 1 bypasses triage, so RESUS
  bay 1 and physician 1 are assigned the same minute: WT = 0. Treatment runs 20
  minutes, so 102 leaves at minute 22, exactly the record the project description
  prints as its example.
- Minute 3: 101 finishes triage and takes ACUTE bay 3 with physician 2. BT = 3,
  so WT = 3 - 1 = 2.
- Minute 7: `D 7 101 5` sends 101 to diagnostics for 5 minutes while it keeps
  ACUTE bay 3. Treatment resumes at minute 12 with 8 minutes left, so 101 leaves
  at minute 20 with ST = 2 triage + 5 diagnostics + 12 treatment = 19.
- Minutes 10 to 12: 104 (ESI 2, ACUTE) is triaged, then takes ACUTE bay 4 and
  leaves at 27 with ST = 2 + 15 = 17.
- 103 (ESI 4, FAST) is triaged at minutes 4 to 5 and treated in FAST bay 7 for 8
  minutes, leaving at 14.

The KPIs match the same arithmetic: 4 patients, waiting times 2, 0, 2, 2
(average 1.5), service times 19, 20, 10, 17 (average 16.5), and the bay minutes
add up to RESUS 20 of 54, ACUTE 32 of 108, FAST 8 of 81.

## demo_rules.txt: the rules the sample cannot show

`./er_sim demo_rules.txt` runs a small ER with one RESUS bay, one ACUTE bay, two
FAST bays, one nurse and two physicians, and shows in one run:

- the ESI 1 overflow rule: 204 takes a free ACUTE bay because RESUS is taken;
- acuity escalation: 203 and 204 are logged as escalated when they pass the
  15 minute threshold;
- the nurse break policy: after 2 patients the only nurse goes on break for 3
  minutes, so 205 waits in the triage line;
- a walkout: 205 has MaxWait 3, waits 4 minutes and leaves without being seen.

## The files

    main.cpp            the whole program, one file, 1070 lines
    sample_input.txt    the sample from the project description
    demo_rules.txt      a small ER that shows overflow, escalation, breaks, walkout
    Makefile            optional; the g++ line above is enough

Inside `main.cpp`, top to bottom: the enums and the three constants (13-21), the
structs `Patient`, `Bay` and `Clinician` (23-91), the event struct and the wait
key (92-105), the small free functions that work on them (106-163), the hash
table `PatientIndex` (168-220), the circular queue `FifoQueue` (222-255), the two
priority queues `EventQueue` (257-305) and `WaitQueue` (307-376), the
`ERSimulator` class (378-852) with the minute pipeline, the rules, the interactive
view and the growable arrays, then the input reader `readInput` (872-941), the
output builders `recordsText` (943-970) and `summaryText` (972-1016), and
`main()` (1022-1070).

The four growable containers of the earlier version are gone. Bays, nurses and
physicians are one `new[]` each, sized from the configuration line; patients,
completed patients and the minute's log lines are three plain arrays inside the
simulator that double when they fill up.

## The requirements, and where each one is

| What the project asks for | Where it is |
| --- | --- |
| Discrete-event timestep engine, one minute per step | `ERSimulator::step()` (457) |
| The pipeline: releases, then events, then escalation, then assignment | `doCompletions()` (516), `doEvents()` (564), `doEscalations()` (573), `assign()` (602) |
| Input file format and the A / D / L event codes | `readInput()` (872) |
| Triage by a nurse, 2 timesteps | `assign()` (602), `TRIAGE_TIME` (19) |
| ESI 1 bypasses triage | `ERSimulator::arrive()` (479) |
| Clinical zones and bays with Free / Occupied / Cleaning | `Bay` (52), `doCompletions()` (516) |
| ESI 1 overflow into a free ACUTE bay | `freeBayFor()` (649) |
| Nurses and physicians with break counters | `tickClinician()` (142), `breakEvery`, `breakLen` |
| Diagnostics holding the bay | `startDiag()` (492), the diagnostics branch of `doCompletions()` |
| Dynamic acuity escalation | `score()` (128), `doEscalations()` (573) |
| Walkouts (LWBS) | `walkout()` (689), the MaxWait check in `doEscalations()` |
| Output records `DT PID ESI AT WT ST Status`, sorted by DT | `recordsText()` (943) |
| The four KPI groups | `summaryText()` (972) |
| Interactive mode snapshots | `ERSimulator::show()` (806) |
| Silent mode | `ERSimulator::run()` (443); `main()` writes the file |
| Suggested classes (ERSimulator, Patient, TreatmentBay, Clinician, Event, IOManager, UI) | `ERSimulator`, `Patient`, `Bay` (the treatment bay), `Clinician` and `Event` are types; input, records and the KPI summary are three plain functions instead of an `IOManager` class, and the interactive view is part of the simulator instead of a `UI` class |
| No global variables | every piece of mutable state is a member of `ERSimulator`; the only file-scope variables are the three `const int` constants at the top |
| Deterministic tie-breaking | `WaitKey` (97): score, then arrival time, then patient id |

## The data structures

The course grades the structures, so every one of them is written out by hand,
and each one is a lecture topic:

| Structure | Where | Cost |
| --- | --- | --- |
| Arrays made with `new[]` and `delete[]`, lecture 2 | bays, nurses and physicians in `configure()` (419); the three growable arrays in `addPatient()` (756), `addCompleted()` (767), `addStep()` (778) | add O(1) amortised, doubling when full |
| Structs and classes, lecture 1 | `Patient` (23), `Bay` (52), `Clinician` (70), `Event` (92), and the five classes | - |
| Circular queue, lecture 5 | `FifoQueue` (222) | push O(1), pop O(1) |
| Linked list, lecture 4 | the nodes of the hash table inside `PatientIndex` (168) | walk one bucket |
| Hash table with separate chaining, lecture 8 | `PatientIndex` (168), 64 buckets | find O(1) on average |
| Priority queue kept as an ordered array, lecture 5, no heap | `EventQueue` (257), `WaitQueue` (307) | insert O(n), extract O(1) |
| Selection sort, lecture 9 | `recordsText()` (943) | O(n^2) |

- **The growable arrays**: patients, completed patients and the minute's log
  lines each have a pointer, a count and a capacity, and an add function that
  doubles the array with `new[]`, copies the old contents across, and frees the
  old block with `delete[]`. The patients themselves are separate objects made
  with `new Patient(...)`, freed in the destructor; the arrays only hold
  pointers to them. Bays, nurses and physicians never grow, so they are one
  `new[]` each, sized from the first line of the input file.
- **`FifoQueue`**: a circular array, so push and pop are O(1) and nothing is
  shifted. It is the triage line, where the description asks for a plain FIFO
  queue.
- **`PatientIndex`**: a fixed array of 64 buckets, each bucket a short linked
  list of nodes, so a `D` or `L` event finds its patient without searching the
  patient list. The index only borrows the patients; the simulator owns them.
- **`EventQueue` and `WaitQueue`**: the same priority queue written twice, once
  keyed by timestep for the event list and once keyed by `WaitKey` for a zone
  waitlist. Insert walks along the array to the right place and shifts the tail
  up by one; extract takes the front and moves the head along. Ties keep their
  insertion order, so two events at the same timestep are handled in the order
  they were read.
- **Selection sort in `recordsText()`**: sorts the completed patients by
  departure time, then by patient id, before the records are printed.

## Assumptions worth knowing before the discussion

- **Triage duration** is 2 timesteps, as the project description states
  (`TRIAGE_TIME`).
- **Cleaning time** is 1 minute: the description says a bay needs "a brief
  turnaround buffer" without giving a number, so `CLEAN_TIME = 1`.
- **Alpha** in the priority score is 10: the description leaves it to the
  developer. With `(6 - ESI) * 100`, ten points per escalation step means a
  patient gains a full acuity level after ten threshold periods. It is one named
  constant, `ALPHA`, at the top of `main.cpp`.
- **The zone waitlists are rebuilt every minute**, because the score depends on
  how long a patient has waited; a queue keyed once at arrival would go stale.
- **A physician stays with a patient** from the bay assignment until discharge,
  including the diagnostic period, and is freed at discharge.
- **Ties** are broken by priority score, then earlier arrival, then smaller
  patient id, as the description's guideline asks.
- **The sample input cannot produce one of the two example lines** printed in
  section 6.4 of the description. It shows `25 103 4 4 21 0 Left_LWBS`, but with
  3 FAST bays free from minute 4, patient 103 is triaged and treated in FAST bay
  7 and leaves at minute 14, so the `L 25 103` event finds nobody waiting. The
  other example line, `22 102 1 2 0 20 Discharged`, is reproduced exactly. Both
  lines are labelled as example lines in the description; the rules as written
  are what the program follows.

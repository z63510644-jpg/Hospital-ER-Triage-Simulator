// ER triage simulator - Data Structures course project
// build: g++ -std=c++17 -O2 -o er_sim main.cpp

#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>

using namespace std;

class Patient;

// ---------------------------------------------------------------------------
// Arrays.
// Every list the simulator keeps is one of these hand-written growable arrays:
// an array made with new[], copied into a bigger one when it fills up, and
// released with delete[] in the destructor.
// ---------------------------------------------------------------------------

class PatientList {
public:
    PatientList() : items_(nullptr), count_(0), capacity_(0) {}
    ~PatientList() { delete[] items_; }

    void add(Patient* item) {
        if (count_ == capacity_) grow(capacity_ == 0 ? 8 : capacity_ * 2);
        items_[count_] = item;
        ++count_;
    }

    int size() const { return count_; }
    Patient*& at(int index) { return items_[index]; }
    Patient* at(int index) const { return items_[index]; }

private:
    PatientList(const PatientList&);
    PatientList& operator=(const PatientList&);

    void grow(int newCapacity) {
        Patient** bigger = new Patient*[newCapacity];
        for (int i = 0; i < count_; ++i) bigger[i] = items_[i];
        delete[] items_;
        items_ = bigger;
        capacity_ = newCapacity;
    }

    Patient** items_;
    int count_;
    int capacity_;
};

class StringList {
public:
    StringList() : items_(nullptr), count_(0), capacity_(0) {}
    ~StringList() { delete[] items_; }

    void add(const string& text) {
        if (count_ == capacity_) grow(capacity_ == 0 ? 8 : capacity_ * 2);
        items_[count_] = text;
        ++count_;
    }

    int size() const { return count_; }
    const string& at(int index) const { return items_[index]; }
    void clear() { count_ = 0; }

private:
    StringList(const StringList&);
    StringList& operator=(const StringList&);

    void grow(int newCapacity) {
        string* bigger = new string[newCapacity];
        for (int i = 0; i < count_; ++i) bigger[i] = items_[i];
        delete[] items_;
        items_ = bigger;
        capacity_ = newCapacity;
    }

    string* items_;
    int count_;
    int capacity_;
};

// ---------------------------------------------------------------------------
// Lecture 5: a queue, written as a circular array so that both ends wrap round
// and nothing is ever shifted.
// ---------------------------------------------------------------------------

class FifoQueue {
public:
    FifoQueue() : slots_(nullptr), capacity_(0), head_(0), count_(0) {}
    ~FifoQueue() { delete[] slots_; }

    void push(int item) {
        if (count_ == capacity_) grow(capacity_ == 0 ? 8 : capacity_ * 2);
        int tail = (head_ + count_) % capacity_;
        slots_[tail] = item;
        ++count_;
    }

    int pop() {
        int item = slots_[head_];
        head_ = (head_ + 1) % capacity_;
        --count_;
        return item;
    }

    bool empty() const { return count_ == 0; }
    int size() const { return count_; }

private:
    FifoQueue(const FifoQueue&);
    FifoQueue& operator=(const FifoQueue&);

    void grow(int newCapacity) {
        int* bigger = new int[newCapacity];
        for (int i = 0; i < count_; ++i) bigger[i] = slots_[(head_ + i) % capacity_];
        delete[] slots_;
        slots_ = bigger;
        capacity_ = newCapacity;
        head_ = 0;
    }

    int* slots_;
    int capacity_;
    int head_;
    int count_;
};

// ---------------------------------------------------------------------------
// Lecture 8: hashing with separate chaining. A fixed array of buckets, each
// bucket a short linked list of nodes.
// ---------------------------------------------------------------------------

class PatientIndex {
public:
    PatientIndex() : count_(0) {
        for (int i = 0; i < BUCKET_COUNT; ++i) buckets_[i] = nullptr;
    }

    ~PatientIndex() {
        for (int i = 0; i < BUCKET_COUNT; ++i) {
            IndexNode* node = buckets_[i];
            while (node != nullptr) {
                IndexNode* following = node->next;
                delete node;
                node = following;
            }
        }
    }

    void insert(int pid, Patient* patient) {
        int bucket = bucketFor(pid);
        IndexNode* node = buckets_[bucket];
        while (node != nullptr) {
            if (node->pid == pid) {
                node->patient = patient;
                return;
            }
            node = node->next;
        }
        IndexNode* fresh = new IndexNode;
        fresh->pid = pid;
        fresh->patient = patient;
        fresh->next = buckets_[bucket];
        buckets_[bucket] = fresh;
        ++count_;
    }

    Patient* find(int pid) const {
        IndexNode* node = buckets_[bucketFor(pid)];
        while (node != nullptr) {
            if (node->pid == pid) return node->patient;
            node = node->next;
        }
        return nullptr;
    }

    int size() const { return count_; }

private:
    static const int BUCKET_COUNT = 64;

    struct IndexNode {
        int pid;
        Patient* patient;
        IndexNode* next;
    };

    PatientIndex(const PatientIndex&);
    PatientIndex& operator=(const PatientIndex&);

    int bucketFor(int pid) const {
        int key = pid < 0 ? -pid : pid;
        return key % BUCKET_COUNT;
    }

    IndexNode* buckets_[BUCKET_COUNT];
    int count_;
};

const int PatientIndex::BUCKET_COUNT;

// ---------------------------------------------------------------------------
// Enums, constants and the plain records the simulator works with.
// ---------------------------------------------------------------------------

const int TRIAGE_DURATION = 2;
const int CLEANING_DURATION = 1;
const int ESCALATION_ALPHA = 10;

enum Zone { RESUS = 0, ACUTE = 1, FAST = 2, ZONE_COUNT = 3 };

enum PatientStatus {
    WAITING_TRIAGE, IN_TRIAGE, WAITING_BAY, IN_TREATMENT, IN_DIAGNOSTICS, DISCHARGED, LEFT_LWBS
};

enum BayStatus { BAY_FREE, BAY_OCCUPIED, BAY_CLEANING };

enum ClinicianRole { TRIAGE_NURSE, PHYSICIAN };

enum ClinicianStatus { AVAILABLE, BUSY, ON_BREAK };

string zoneName(Zone zone) {
    if (zone == RESUS) return "RESUS";
    if (zone == ACUTE) return "ACUTE";
    return "FAST";
}

Zone zoneFromName(const string& name) {
    if (name == "RESUS") return RESUS;
    if (name == "FAST") return FAST;
    return ACUTE;
}

string statusName(PatientStatus status) {
    switch (status) {
        case WAITING_TRIAGE: return "Waiting_Triage";
        case IN_TRIAGE: return "In_Triage";
        case WAITING_BAY: return "Waiting_Bay";
        case IN_TREATMENT: return "In_Treatment";
        case IN_DIAGNOSTICS: return "In_Diagnostics";
        case DISCHARGED: return "Discharged";
        default: return "Left_LWBS";
    }
}

struct Patient {
    Patient(int pid, int esi, Zone zone, int maxWait, int treatLen, int arrival)
        : pid(pid), esi(esi), zone(zone), maxWait(maxWait), treatLen(treatLen), arrival(arrival) {}

    int pid, esi;
    Zone zone;
    int maxWait, treatLen, arrival;
    int triageTime = 0, bayTime = 0, departure = 0;
    PatientStatus status = WAITING_TRIAGE;
    int triageRemaining = 0, diagnosticsRemaining = 0, treatLeft = 0;
    int serviceTriage_ = 0, serviceDiagnostics_ = 0, serviceTreatment_ = 0;
    bool escalated = false;
};

int score(const Patient& p, int now, int escThreshold) {
    int steps = escThreshold > 0 ? (now - p.arrival) / escThreshold : 0;
    return (6 - p.esi) * 100 + ESCALATION_ALPHA * steps;
}

int waitingTime(const Patient& p) {
    if (p.status == LEFT_LWBS) return p.departure - p.arrival;
    return p.bayTime - p.arrival;
}

int serviceTime(const Patient& p) {
    return p.serviceTriage_ + p.serviceDiagnostics_ + p.serviceTreatment_;
}

struct TreatmentBay {
    TreatmentBay() : id(0), zone(RESUS) {}
    TreatmentBay(int id, Zone zone) : id(id), zone(zone) {}

    int id;
    Zone zone;
    BayStatus status = BAY_FREE;
    int patientId = -1;
    int remaining = 0;
};

class BayList {
public:
    BayList() : items_(nullptr), count_(0), capacity_(0) {}
    ~BayList() { delete[] items_; }

    void add(const TreatmentBay& bay) {
        if (count_ == capacity_) grow(capacity_ == 0 ? 8 : capacity_ * 2);
        items_[count_] = bay;
        ++count_;
    }

    int size() const { return count_; }
    TreatmentBay& at(int index) { return items_[index]; }
    const TreatmentBay& at(int index) const { return items_[index]; }

private:
    BayList(const BayList&);
    BayList& operator=(const BayList&);

    void grow(int newCapacity) {
        TreatmentBay* bigger = new TreatmentBay[newCapacity];
        for (int i = 0; i < count_; ++i) bigger[i] = items_[i];
        delete[] items_;
        items_ = bigger;
        capacity_ = newCapacity;
    }

    TreatmentBay* items_;
    int count_;
    int capacity_;
};

struct Clinician {
    Clinician() : id(0), role(TRIAGE_NURSE) {}
    Clinician(int id, ClinicianRole role) : id(id), role(role) {}

    int id;
    ClinicianRole role;
    ClinicianStatus status = AVAILABLE;
    int busyRemaining = 0;
    int handled_ = 0;
    int breakRemaining_ = 0;
    int patientId = -1;
};

bool tickClinician(Clinician& c, int breakEvery, int breakLen) {
    if (c.status == ON_BREAK) {
        --c.breakRemaining_;
        if (c.breakRemaining_ <= 0) {
            c.status = AVAILABLE;
            c.breakRemaining_ = 0;
        }
        return false;
    }
    if (c.status != BUSY) return false;
    --c.busyRemaining;
    if (c.busyRemaining > 0) return false;
    c.status = AVAILABLE;
    c.patientId = -1;
    ++c.handled_;
    if (breakEvery > 0 && c.handled_ >= breakEvery) {
        c.handled_ = 0;
        c.status = ON_BREAK;
        c.breakRemaining_ = breakLen;
    }
    return true;
}

class ClinicianList {
public:
    ClinicianList() : items_(nullptr), count_(0), capacity_(0) {}
    ~ClinicianList() { delete[] items_; }

    void add(const Clinician& clinician) {
        if (count_ == capacity_) grow(capacity_ == 0 ? 8 : capacity_ * 2);
        items_[count_] = clinician;
        ++count_;
    }

    int size() const { return count_; }
    Clinician& at(int index) { return items_[index]; }
    const Clinician& at(int index) const { return items_[index]; }

private:
    ClinicianList(const ClinicianList&);
    ClinicianList& operator=(const ClinicianList&);

    void grow(int newCapacity) {
        Clinician* bigger = new Clinician[newCapacity];
        for (int i = 0; i < count_; ++i) bigger[i] = items_[i];
        delete[] items_;
        items_ = bigger;
        capacity_ = newCapacity;
    }

    Clinician* items_;
    int count_;
    int capacity_;
};

class ERSimulator;

struct Event {
    char type;               // 'A' arrival, 'D' diagnostics, 'L' leave
    int ts, pid, esi, maxWait, treatment, duration;
    Zone zone;
};

struct WaitKey {
    int negScore;
    int arrival;
    int pid;

    bool operator<(const WaitKey& other) const {
        if (negScore != other.negScore) return negScore < other.negScore;
        if (arrival != other.arrival) return arrival < other.arrival;
        return pid < other.pid;
    }
};

// ---------------------------------------------------------------------------
// The priority queue, as the lectures present it: a concept, not a heap. The
// items are kept in an array in priority order, so insert walks to the right
// place and shifts the rest along (O(n)) and extract takes the front (O(1)).
// Two of them are needed, one keyed by timestep for the event list and one
// keyed by WaitKey for each zone's waitlist.
// ---------------------------------------------------------------------------

class EventQueue {
public:
    EventQueue() : entries_(nullptr), capacity_(0), head_(0), end_(0), pushes_(0) {}
    ~EventQueue() { delete[] entries_; }

    void push(const Event& event) {
        Entry entry;
        entry.event = event;
        entry.order = ++pushes_;
        makeRoom();
        int position = head_;
        while (position < end_ && !before(entry, entries_[position])) ++position;
        for (int i = end_; i > position; --i) entries_[i] = entries_[i - 1];
        entries_[position] = entry;
        ++end_;
    }

    Event pop() {
        Event top = entries_[head_].event;
        ++head_;
        if (head_ == end_) {
            head_ = 0;
            end_ = 0;
        }
        return top;
    }

    bool empty() const { return head_ == end_; }
    int size() const { return end_ - head_; }
    const Event* peek() const { return head_ == end_ ? nullptr : &entries_[head_].event; }

private:
    struct Entry {
        Event event;
        unsigned long order;
    };

    EventQueue(const EventQueue&);
    EventQueue& operator=(const EventQueue&);

    static bool before(const Entry& a, const Entry& b) {
        if (a.event.ts != b.event.ts) return a.event.ts < b.event.ts;
        return a.order < b.order;
    }

    void makeRoom() {
        if (end_ < capacity_) return;
        if (head_ > 0) compact();
        if (end_ == capacity_) grow(capacity_ == 0 ? 8 : capacity_ * 2);
    }

    void compact() {
        for (int i = head_; i < end_; ++i) entries_[i - head_] = entries_[i];
        end_ -= head_;
        head_ = 0;
    }

    void grow(int newCapacity) {
        Entry* bigger = new Entry[newCapacity];
        int size = end_ - head_;
        for (int i = 0; i < size; ++i) bigger[i] = entries_[head_ + i];
        delete[] entries_;
        entries_ = bigger;
        capacity_ = newCapacity;
        head_ = 0;
        end_ = size;
    }

    Entry* entries_;
    int capacity_;
    int head_;
    int end_;
    unsigned long pushes_;
};

class WaitQueue {
public:
    WaitQueue() : entries_(nullptr), capacity_(0), head_(0), end_(0), pushes_(0) {}
    ~WaitQueue() { delete[] entries_; }

    void push(const WaitKey& key, int pid) {
        Entry entry;
        entry.key = key;
        entry.pid = pid;
        entry.order = ++pushes_;
        makeRoom();
        int position = head_;
        while (position < end_ && !before(entry, entries_[position])) ++position;
        for (int i = end_; i > position; --i) entries_[i] = entries_[i - 1];
        entries_[position] = entry;
        ++end_;
    }

    int pop() {
        int pid = entries_[head_].pid;
        ++head_;
        if (head_ == end_) {
            head_ = 0;
            end_ = 0;
        }
        return pid;
    }

    int front() const { return entries_[head_].pid; }
    int pidAt(int index) const { return entries_[head_ + index].pid; }

    bool empty() const { return head_ == end_; }
    int size() const { return end_ - head_; }
    void clear() { head_ = 0; end_ = 0; pushes_ = 0; }

private:
    struct Entry {
        WaitKey key;
        int pid;
        unsigned long order;
    };

    WaitQueue(const WaitQueue&);
    WaitQueue& operator=(const WaitQueue&);

    static bool before(const Entry& a, const Entry& b) {
        if (a.key < b.key) return true;
        if (b.key < a.key) return false;
        return a.order < b.order;
    }

    void makeRoom() {
        if (end_ < capacity_) return;
        if (head_ > 0) compact();
        if (end_ == capacity_) grow(capacity_ == 0 ? 8 : capacity_ * 2);
    }

    void compact() {
        for (int i = head_; i < end_; ++i) entries_[i - head_] = entries_[i];
        end_ -= head_;
        head_ = 0;
    }

    void grow(int newCapacity) {
        Entry* bigger = new Entry[newCapacity];
        int size = end_ - head_;
        for (int i = 0; i < size; ++i) bigger[i] = entries_[head_ + i];
        delete[] entries_;
        entries_ = bigger;
        capacity_ = newCapacity;
        head_ = 0;
        end_ = size;
    }

    Entry* entries_;
    int capacity_;
    int head_;
    int end_;
    unsigned long pushes_;
};

class ERSimulator {
public:
    ERSimulator() {}
    ~ERSimulator() {
        for (int i = 0; i < patients.size(); ++i) delete patients.at(i);
    }

    void configure(int resus, int acute, int fast, int nurses, int physicians,
                   int escThreshold, int breakEvery, int breakLen);

    void addEvent(const Event& event);
    void run();
    bool runStep();

    bool finished() const;
    Patient* patient(int pid) { return index_.find(pid); }
    const WaitQueue& zoneQueue(Zone zone) const { return zoneQueues_[zone]; }

    double occupied(Zone zone) const { return occupiedMinutes_[zone]; }
    double busyMinutes(ClinicianRole role) const;
    int baysIn(Zone zone) const { return baysInZone_[zone]; }
    int nurseCount() const { return nurses.size(); }
    int docCount() const { return physicians.size(); }

    void arrive(int pid, int esi, Zone zone, int maxWait, int treatment);
    void startDiag(int pid, int duration);
    void leave(int pid);

    int waitingCount() const;
    int activeCount() const;

public:
    const Event* nextEvent() const {
        return events_.peek();
    }
    void doCompletions();
    void doEvents();
    void doEscalations();
    void assign();
    void rebuildQueues();
    void log(const string& line);
    void discharge(Patient& patient);
    void walkout(Patient& patient);
    void freeClinician(Clinician& clinician);
    TreatmentBay* freeBayFor(Zone zone, int esi);
    Clinician* freeDoc();

    int clock = 0;
    int escThreshold = 15;
    int breakInterval_ = 5;
    int breakDuration_ = 3;

    EventQueue events_;
    PatientList patients;
    PatientIndex index_;
    BayList bays;
    ClinicianList nurses;
    ClinicianList physicians;
    WaitQueue zoneQueues_[ZONE_COUNT];
    FifoQueue triageQueue_;
    PatientList completed;
    StringList logLines;
    StringList stepLines;
    int baysInZone_[ZONE_COUNT] = {0, 0, 0};
    double occupiedMinutes_[ZONE_COUNT] = {0, 0, 0};
    double nurseBusyMinutes_ = 0;
    double physicianBusyMinutes_ = 0;
    int escalated = 0;

private:
    ERSimulator(const ERSimulator&);
    ERSimulator& operator=(const ERSimulator&);
};

void ERSimulator::configure(int resus, int acute, int fast, int nurseN, int docN,
                            int escTh, int brkEvery, int brkLen) {
    escThreshold = escTh;
    breakInterval_ = brkEvery;
    breakDuration_ = brkLen;
    baysInZone_[RESUS] = resus;
    baysInZone_[ACUTE] = acute;
    baysInZone_[FAST] = fast;
    int nextBayId = 1;
    for (int i = 0; i < resus; ++i) bays.add(TreatmentBay(nextBayId++, RESUS));
    for (int i = 0; i < acute; ++i) bays.add(TreatmentBay(nextBayId++, ACUTE));
    for (int i = 0; i < fast; ++i) bays.add(TreatmentBay(nextBayId++, FAST));
    for (int i = 1; i <= nurseN; ++i) nurses.add(Clinician(i, TRIAGE_NURSE));
    for (int i = 1; i <= docN; ++i) physicians.add(Clinician(i, PHYSICIAN));
}

void ERSimulator::addEvent(const Event& event) {
    events_.push(event);
}

bool ERSimulator::finished() const {
    if (!events_.empty()) return false;
    for (int i = 0; i < patients.size(); ++i) {
        PatientStatus status = patients.at(i)->status;
        if (status != DISCHARGED && status != LEFT_LWBS) return false;
    }
    return true;
}

void ERSimulator::run() {
    while (runStep()) {
    }
}

bool ERSimulator::runStep() {
    if (finished()) return false;
    ++clock;
    stepLines.clear();
    doCompletions();
    doEvents();
    doEscalations();
    assign();
    for (int i = 0; i < bays.size(); ++i) {
        if (bays.at(i).status == BAY_OCCUPIED) occupiedMinutes_[bays.at(i).zone] += 1;
    }
    for (int i = 0; i < nurses.size(); ++i) {
        if (nurses.at(i).status == BUSY) nurseBusyMinutes_ += 1;
    }
    for (int i = 0; i < physicians.size(); ++i) {
        if (physicians.at(i).status == BUSY) physicianBusyMinutes_ += 1;
    }
    return true;
}

void ERSimulator::log(const string& line) {
    logLines.add(line);
    stepLines.add(line);
}

void ERSimulator::doCompletions() {
    for (int i = 0; i < patients.size(); ++i) {
        Patient* patient = patients.at(i);
        if (patient->status == IN_TRIAGE) ++patient->serviceTriage_;
    }

    for (int i = 0; i < nurses.size(); ++i) {
        Clinician& nurse = nurses.at(i);
        int pid = nurse.patientId;
        if (!tickClinician(nurse, breakInterval_, breakDuration_)) continue;
        Patient* patient = index_.find(pid);
        if (patient != nullptr && patient->status == IN_TRIAGE) {
            patient->status = WAITING_BAY;
            log(to_string(clock) + " triage done: " + to_string(pid));
        }
    }

    for (int i = 0; i < bays.size(); ++i) {
        TreatmentBay& bay = bays.at(i);
        if (bay.status == BAY_CLEANING) {
            if (--bay.remaining <= 0) bay.status = BAY_FREE, bay.patientId = -1, bay.remaining = 0;
            continue;
        }
        if (bay.status != BAY_OCCUPIED) continue;
        Patient* patient = index_.find(bay.patientId);
        if (patient == nullptr) {
            bay.status = BAY_FREE, bay.patientId = -1, bay.remaining = 0;
            continue;
        }
        if (patient->status == IN_DIAGNOSTICS) {
            ++patient->serviceDiagnostics_;
            if (--patient->diagnosticsRemaining <= 0) {
                patient->status = IN_TREATMENT;
                log(to_string(clock) + " diagnostics done: " + to_string(patient->pid));
            }
            continue;
        }
        ++patient->serviceTreatment_;
        --bay.remaining;
        if (--patient->treatLeft <= 0) discharge(*patient);
    }
}

void ERSimulator::doEvents() {
    while (!events_.empty() && nextEvent()->ts == clock) {
        Event event = events_.pop();
        if (event.type == 'A') arrive(event.pid, event.esi, event.zone, event.maxWait, event.treatment);
        else if (event.type == 'D') startDiag(event.pid, event.duration);
        else leave(event.pid);
    }
}

void ERSimulator::doEscalations() {
    for (int i = 0; i < patients.size(); ++i) {
        Patient& patient = *patients.at(i);
        if (patient.status != WAITING_TRIAGE && patient.status != WAITING_BAY) continue;
        int waited = clock - patient.arrival;
        if (!patient.escalated && escThreshold > 0 && waited >= escThreshold) {
            patient.escalated = true;
            ++escalated;
            log(to_string(clock) + " escalated: " + to_string(patient.pid) +
                " (waiting " + to_string(waited) + ")");
        }
        if (patient.esi >= 3 && waited > patient.maxWait) walkout(patient);
    }
    rebuildQueues();
}

void ERSimulator::rebuildQueues() {
    for (int z = 0; z < ZONE_COUNT; ++z) zoneQueues_[z].clear();
    for (int i = 0; i < patients.size(); ++i) {
        Patient& patient = *patients.at(i);
        if (patient.status != WAITING_BAY) continue;
        WaitKey key;
        key.negScore = -score(patient, clock, escThreshold);
        key.arrival = patient.arrival;
        key.pid = patient.pid;
        zoneQueues_[patient.zone].push(key, patient.pid);
    }
}

void ERSimulator::assign() {
    while (!triageQueue_.empty()) {
        Clinician* nurse = nullptr;
        for (int i = 0; i < nurses.size(); ++i) {
            if (nurses.at(i).status == AVAILABLE) {
                nurse = &nurses.at(i);
                break;
            }
        }
        if (nurse == nullptr) break;
        int pid = triageQueue_.pop();
        Patient* patient = index_.find(pid);
        if (patient == nullptr || patient->status != WAITING_TRIAGE) continue;
        patient->status = IN_TRIAGE;
        patient->triageTime = clock;
        patient->triageRemaining = TRIAGE_DURATION;
        nurse->status = BUSY;
        nurse->busyRemaining = TRIAGE_DURATION;
        nurse->patientId = pid;
        log(to_string(clock) + " triage start: " + to_string(pid) + " nurse " + to_string(nurse->id));
    }

    for (int z = 0; z < ZONE_COUNT; ++z) {
        while (!zoneQueues_[z].empty()) {
            int pid = zoneQueues_[z].front();
            Patient* patient = index_.find(pid);
            if (patient == nullptr || patient->status != WAITING_BAY) {
                zoneQueues_[z].pop();
                continue;
            }
            TreatmentBay* bay = freeBayFor((Zone)(z), patient->esi);
            Clinician* physician = freeDoc();
            if (bay == nullptr || physician == nullptr) break;
            zoneQueues_[z].pop();
            patient->status = IN_TREATMENT;
            patient->bayTime = clock;
            patient->treatLeft = patient->treatLen;
            bay->status = BAY_OCCUPIED;
            bay->patientId = pid;
            bay->remaining = patient->treatLen;
            physician->status = BUSY;
            physician->busyRemaining = patient->treatLen;
            physician->patientId = pid;
            log(to_string(clock) + " bay " + to_string(bay->id) + " " +
                zoneName(bay->zone) + ": patient " + to_string(pid) + " physician " + to_string(physician->id));
        }
    }
}

TreatmentBay* ERSimulator::freeBayFor(Zone zone, int esi) {
    for (int i = 0; i < bays.size(); ++i) {
        if (bays.at(i).zone == zone && bays.at(i).status == BAY_FREE) return &bays.at(i);
    }
    if (zone == RESUS && esi == 1) {
        for (int i = 0; i < bays.size(); ++i) {
            if (bays.at(i).zone == ACUTE && bays.at(i).status == BAY_FREE) return &bays.at(i);
        }
    }
    return nullptr;
}

Clinician* ERSimulator::freeDoc() {
    for (int i = 0; i < physicians.size(); ++i) {
        if (physicians.at(i).status == AVAILABLE) return &physicians.at(i);
    }
    return nullptr;
}

void ERSimulator::arrive(int pid, int esi, Zone zone, int maxWait, int treatment) {
    Patient* patient = new Patient(pid, esi, zone, maxWait, treatment, clock);
    index_.insert(pid, patient);
    patients.add(patient);
    log(to_string(clock) + " arrival: " + to_string(pid) + " ESI " + to_string(esi) + " " + zoneName(zone));
    if (esi == 1) {
        patient->status = WAITING_BAY;   // ESI 1 bypasses triage
    } else {
        patient->status = WAITING_TRIAGE;
        triageQueue_.push(pid);
    }
}

void ERSimulator::startDiag(int pid, int duration) {
    Patient* patient = index_.find(pid);
    if (patient == nullptr || patient->status != IN_TREATMENT) {
        log(to_string(clock) + " diagnostics ignored: " + to_string(pid));
        return;
    }
    patient->status = IN_DIAGNOSTICS;
    patient->diagnosticsRemaining = duration;
    log(to_string(clock) + " diagnostics start: " + to_string(pid) + " for " + to_string(duration));
}

void ERSimulator::leave(int pid) {
    Patient* patient = index_.find(pid);
    if (patient == nullptr || (patient->status != WAITING_TRIAGE && patient->status != WAITING_BAY)) {
        log(to_string(clock) + " leave ignored: " + to_string(pid));
        return;
    }
    if (patient->esi <= 2) {
        log(to_string(clock) + " leave refused, ESI " + to_string(patient->esi) + ": " + to_string(pid));
        return;
    }
    walkout(*patient);
}

void ERSimulator::discharge(Patient& patient) {
    patient.departure = clock;
    patient.status = DISCHARGED;
    completed.add(&patient);
    for (int i = 0; i < bays.size(); ++i) {
        if (bays.at(i).patientId == patient.pid) {
            bays.at(i).status = BAY_CLEANING;
            bays.at(i).patientId = -1;
            bays.at(i).remaining = CLEANING_DURATION;
        }
    }
    for (int i = 0; i < physicians.size(); ++i) {
        if (physicians.at(i).patientId == patient.pid) freeClinician(physicians.at(i));
    }
    log(to_string(clock) + " discharged: " + to_string(patient.pid));
}

void ERSimulator::walkout(Patient& patient) {
    patient.departure = clock;
    patient.status = LEFT_LWBS;
    completed.add(&patient);
    log(to_string(clock) + " left without being seen: " + to_string(patient.pid));
}

void ERSimulator::freeClinician(Clinician& clinician) {
    clinician.status = AVAILABLE;
    clinician.busyRemaining = 0;
    clinician.patientId = -1;
}

double ERSimulator::busyMinutes(ClinicianRole role) const {
    return role == TRIAGE_NURSE ? nurseBusyMinutes_ : physicianBusyMinutes_;
}

int ERSimulator::waitingCount() const {
    int count = 0;
    for (int i = 0; i < patients.size(); ++i) {
        PatientStatus status = patients.at(i)->status;
        if (status == WAITING_TRIAGE || status == WAITING_BAY) ++count;
    }
    return count;
}

int ERSimulator::activeCount() const {
    int count = 0;
    for (int i = 0; i < patients.size(); ++i) {
        PatientStatus status = patients.at(i)->status;
        if (status == IN_TRIAGE || status == IN_TREATMENT || status == IN_DIAGNOSTICS) ++count;
    }
    return count;
}




// Hospital Emergency Room & Triage Flow Simulator.
// Build:  g++ -std=c++17 -O2 -o er_sim main.cpp
// Run:    ./er_sim sample_input.txt               silent mode, writes output.txt

string oneDecimal(double value) {
    ostringstream out;
    out << fixed << setprecision(1) << value;
    return out.str();
}

string trim(const string& text) {
    size_t first = text.find_first_not_of(" \t\r\n");
    if (first == string::npos) return string();
    size_t last = text.find_last_not_of(" \t\r\n");
    return text.substr(first, last - first + 1);
}

class IOManager {
public:
    static void readInput(const string& path, ERSimulator& simulator) {
        ifstream file(path);
        if (!file) throw runtime_error("cannot open the file");

        StringList lines;
        string raw;
        while (getline(file, raw)) {
            size_t comment = raw.find('#');
            if (comment != string::npos) raw = raw.substr(0, comment);
            string line = trim(raw);
            if (!line.empty()) lines.add(line);
        }

        int position = 0;

        int resus, acute, fast, nurses, physicians;
        istringstream capacity(takeLine(lines, position));
        capacity >> resus >> acute >> fast >> nurses >> physicians;

        int threshold, breakEvery, breakLen;
        istringstream parameters(takeLine(lines, position));
        parameters >> threshold >> breakEvery >> breakLen;

        simulator.configure(resus, acute, fast, nurses, physicians, threshold, breakEvery, breakLen);

        if (physicians <= 0) throw runtime_error("the configuration needs at least one physician");

        istringstream countLine(takeLine(lines, position));
        int eventCount = 0;
        countLine >> eventCount;
        if (!countLine) throw runtime_error("the event count line is not a number");
        for (int i = 0; i < eventCount; ++i) {
            istringstream parts(takeLine(lines, position));
            string code;
            parts >> code;
            if (code == "A") {
                int ts, pid, esi, maxWait, treatment;
                string zone;
                parts >> ts >> pid >> esi >> zone >> maxWait >> treatment;
                if (ts < 1) throw runtime_error("event at timestep 0: timesteps start at 1");
                Zone arrivalZone = zoneFromName(zone);
                int available = arrivalZone == RESUS ? resus : arrivalZone == ACUTE ? acute : fast;
                if (available <= 0) {
                    throw runtime_error("patient " + to_string(pid) + " needs a " + zone +
                                             " bay but the configuration has none");
                }
                Event event;
                event.type = 'A';
                event.ts = ts;
                event.pid = pid;
                event.esi = esi;
                event.maxWait = maxWait;
                event.treatment = treatment;
                event.duration = 0;
                event.zone = arrivalZone;
                simulator.addEvent(event);
            } else if (code == "D") {
                int ts, pid, duration;
                parts >> ts >> pid >> duration;
                if (ts < 1) throw runtime_error("event at timestep 0: timesteps start at 1");
                Event event;
                event.type = 'D';
                event.ts = ts;
                event.pid = pid;
                event.esi = 0;
                event.maxWait = 0;
                event.treatment = 0;
                event.duration = duration;
                event.zone = ACUTE;
                simulator.addEvent(event);
            } else if (code == "L") {
                int ts, pid;
                parts >> ts >> pid;
                if (ts < 1) throw runtime_error("event at timestep 0: timesteps start at 1");
                Event event;
                event.type = 'L';
                event.ts = ts;
                event.pid = pid;
                event.esi = 0;
                event.maxWait = 0;
                event.treatment = 0;
                event.duration = 0;
                event.zone = ACUTE;
                simulator.addEvent(event);
            } else {
                throw runtime_error("unknown event code: " + code);
            }
        }
    }

    // Lecture 9: selection sort, here over the completed patients by departure
    // time and then patient id.
    static void records(const ERSimulator& simulator, StringList& lines) {
        PatientList ordered;
        for (int i = 0; i < simulator.completed.size(); ++i) ordered.add(simulator.completed.at(i));

        for (int i = 0; i < ordered.size() - 1; ++i) {
            int best = i;
            for (int j = i + 1; j < ordered.size(); ++j) {
                if (earlier(ordered.at(j), ordered.at(best))) best = j;
            }
            if (best != i) {
                Patient* held = ordered.at(i);
                ordered.at(i) = ordered.at(best);
                ordered.at(best) = held;
            }
        }

        for (int i = 0; i < ordered.size(); ++i) {
            Patient& patient = *ordered.at(i);
            lines.add(to_string(patient.departure) + " " + to_string(patient.pid) +
                      " " + to_string(patient.esi) + " " + to_string(patient.arrival) + " " +
                      to_string(waitingTime(patient)) + " " + to_string(serviceTime(patient)) + " " +
                      statusName(patient.status));
        }
    }

    static void summary(const ERSimulator& sim, StringList& lines) {
        int total = sim.completed.size(), discharged = 0, lwbs = 0;
        int perEsi[6] = {0};
        double waitSum[6] = {0}, waitTotal = 0, serviceTotal = 0;
        for (int i = 0; i < sim.completed.size(); ++i) {
            const Patient* p = sim.completed.at(i);
            if (p->status == DISCHARGED) ++discharged;
            else ++lwbs;
            perEsi[p->esi] += 1;
            waitSum[p->esi] += waitingTime(*p);
            waitTotal += waitingTime(*p);
            serviceTotal += serviceTime(*p);
        }
        double minutes = sim.clock > 0 ? sim.clock : 1;
        lines.add("=== SUMMARY ===");
        string counts, perLevel;
        for (int e = 1; e <= 5; ++e) {
            counts += (e > 1 ? string(", ") : string("")) + "ESI " + to_string(e) + ": " + to_string(perEsi[e]);
            perLevel += (e > 1 ? string(", ") : string("")) + to_string(e) + ": " +
                        (perEsi[e] ? oneDecimal(waitSum[e] / perEsi[e]) : "-");
        }
        lines.add("Patients: " + to_string(total) + "  (" + counts + ")");
        lines.add("Discharged: " + to_string(discharged) + ", Left_LWBS: " + to_string(lwbs));
        lines.add("Waiting time: average " + oneDecimal(total ? waitTotal / total : 0) + ", by ESI " + perLevel);
        lines.add("Service time: average " + oneDecimal(total ? serviceTotal / total : 0));
        string zones;
        double occupied = 0;
        int bayCount = 0;
        for (int z = 0; z < ZONE_COUNT; ++z) {
            Zone zone = (Zone)z;
            double percent = sim.baysIn(zone) ? sim.occupied(zone) / (sim.baysIn(zone) * minutes) * 100.0 : 0.0;
            zones += (z ? string(", ") : string("")) + zoneName(zone) + " " + oneDecimal(percent) + "%";
            occupied += sim.occupied(zone);
            bayCount += sim.baysIn(zone);
        }
        lines.add("Bay utilization: " + zones + ", overall " +
                  oneDecimal(bayCount ? occupied / (bayCount * minutes) * 100.0 : 0) + "%");
        double nurse = sim.nurseCount() ? sim.busyMinutes(TRIAGE_NURSE) / (sim.nurseCount() * minutes) * 100.0 : 0.0;
        double doc = sim.docCount() ? sim.busyMinutes(PHYSICIAN) / (sim.docCount() * minutes) * 100.0 : 0.0;
        lines.add("Clinician utilization: nurses " + oneDecimal(nurse) + "%, physicians " + oneDecimal(doc) + "%");
        lines.add("Escalated: " + to_string(sim.escalated) + " patient(s), LWBS rate " +
                  oneDecimal(total ? (double)lwbs / total * 100.0 : 0) + "%");
    }

private:
    static string takeLine(const StringList& lines, int& position) {
        if (position >= lines.size()) throw runtime_error("the input file ended early");
        string line = lines.at(position);
        ++position;
        return line;
    }

    static bool earlier(const Patient* a, const Patient* b) {
        if (a->departure != b->departure) return a->departure < b->departure;
        return a->pid < b->pid;
    }
};

class UI {
public:
    explicit UI(ERSimulator& simulator) : simulator_(simulator) {}

    void run() {
        while (simulator_.runStep()) {
            show();
            cout << "Press Enter for the next minute, or q to stop: " << flush;
            string answer;
            if (!getline(cin, answer)) {
                cout << "\n";
                return;
            }
            string command = trim(answer);
            if (command == "q" || command == "Q") {
                cout << "Stopped early. The output file holds everything that ran.\n";
                return;
            }
        }
    }

private:
    void show() {
        ERSimulator& simulator = simulator_;
        cout << "\n===== MINUTE " << simulator.clock << " =====\n";
        cout << "Active patients: " << simulator.activeCount() << ", waiting: " << simulator.waitingCount() << "\n";

        cout << "Bays:\n";
        for (int z = 0; z < ZONE_COUNT; ++z) {
            cout << "  " << zoneName((Zone)(z)) << ":";
            bool any = false;
            for (int i = 0; i < simulator.bays.size(); ++i) {
                const TreatmentBay& bay = simulator.bays.at(i);
                if (bay.zone != (Zone)(z)) continue;
                any = true;
                cout << "  bay " << bay.id << " ";
                if (bay.status == BAY_FREE) cout << "Free";
                else if (bay.status == BAY_CLEANING) cout << "Cleaning(" << bay.remaining << ")";
                else cout << "P" << bay.patientId << "(" << bay.remaining << ")";
            }
            cout << (any ? "\n" : "  none\n");
        }

        cout << "Waiting queues:\n";
        for (int z = 0; z < ZONE_COUNT; ++z) {
            cout << "  " << zoneName((Zone)(z)) << ":";
            const WaitQueue& waiting = simulator.zoneQueue((Zone)(z));
            if (waiting.empty()) cout << "  empty";
            for (int i = 0; i < waiting.size() && i < 3; ++i) {
                Patient* patient = simulator.patient(waiting.pidAt(i));
                if (patient != nullptr)
                    cout << "  " << patient->pid << " score " << score(*patient, simulator.clock, simulator.escThreshold);
            }
            cout << "\n";
        }

        cout << "Clinicians:\n";
        showClinicians("  nurses", simulator.nurses);
        showClinicians("  physicians", simulator.physicians);

        cout << "This minute:\n";
        if (simulator.stepLines.size() == 0) cout << "  nothing\n";
        for (int i = 0; i < simulator.stepLines.size(); ++i) cout << "  " << simulator.stepLines.at(i) << "\n";
    }

    void showClinicians(const string& label, const ClinicianList& clinicians) {
        cout << label << ":";
        for (int i = 0; i < clinicians.size(); ++i) {
            const Clinician& clinician = clinicians.at(i);
            cout << "  " << clinician.id << " ";
            if (clinician.status == AVAILABLE) cout << "Available";
            else if (clinician.status == ON_BREAK) cout << "On_Break";
            else cout << "Busy(P" << clinician.patientId << ")";
        }
        cout << "\n";
    }

    ERSimulator& simulator_;
};

void printUsage() {
    cout << "usage: er_sim <input file> [--interactive] [--output <file>]\n";
}

int main(int argc, char** argv) {
    string inputPath;
    string outputPath = "output.txt";
    bool interactive = false;

    for (int i = 1; i < argc; ++i) {
        string argument = argv[i];
        if (argument == "--interactive") {
            interactive = true;
        } else if (argument == "--output") {
            if (i + 1 >= argc) {
                cerr << "error: --output needs a file name\n";
                return 1;
            }
            outputPath = argv[++i];
        } else if (argument == "--help" || argument == "-h") {
            printUsage();
            return 0;
        } else if (!argument.empty() && argument[0] == '-') {
            cerr << "error: unknown option " << argument << "\n";
            printUsage();
            return 1;
        } else {
            inputPath = argument;
        }
    }

    if (inputPath.empty()) {
        printUsage();
        return 1;
    }

    ERSimulator simulator;
    try {
        IOManager::readInput(inputPath, simulator);
    } catch (const exception& error) {
        cerr << "error: could not read " << inputPath << ": " << error.what() << "\n";
        return 1;
    }

    if (interactive) {
        UI(simulator).run();
    } else {
        simulator.run();
    }

    StringList summaryLines;
    IOManager::summary(simulator, summaryLines);
    StringList fileLines;
    IOManager::records(simulator, fileLines);
    fileLines.add("");
    for (int i = 0; i < summaryLines.size(); ++i) fileLines.add(summaryLines.at(i));

    ofstream out(outputPath);
    if (!out) {
        cerr << "error: could not write " << outputPath << "\n";
        return 1;
    }
    for (int i = 0; i < fileLines.size(); ++i) out << fileLines.at(i) << "\n";

    for (int i = 0; i < summaryLines.size(); ++i) cout << summaryLines.at(i) << "\n";
    cout << "\nFull log written to " << outputPath << "\n";
    return 0;
}

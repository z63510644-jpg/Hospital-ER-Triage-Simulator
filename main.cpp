// ER triage simulator - Data Structures course project
// build: g++ -std=c++17 -O2 -o er_sim main.cpp

#include <algorithm>
#include <cstddef>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

using namespace std;

class Patient;

template <typename Key, typename Item>
class PriorityQueue {
public:
    void push(const Key& key, const Item& item) {
        Entry entry;
        entry.key = key;
        entry.order = ++pushes_;
        entry.item = item;
        heap_.push_back(entry);
        siftUp(heap_.size() - 1);
    }

    Item pop() {
        Item top = heap_.front().item;
        Entry last = heap_.back();
        heap_.pop_back();
        if (!heap_.empty()) {
            heap_.front() = last;
            siftDown(0);
        }
        return top;
    }

    bool empty() const { return heap_.empty(); }
    size_t size() const { return heap_.size(); }
    const Item* peek() const { return heap_.empty() ? nullptr : &heap_.front().item; }
    Item* peekMutable() { return heap_.empty() ? nullptr : &heap_.front().item; }

    vector<Item> sortedItems() const {
        vector<Entry> copy = heap_;
        for (size_t i = 0; i < copy.size(); ++i) {
            for (size_t j = i + 1; j < copy.size(); ++j) {
                if (before(copy[j], copy[i])) swap(copy[i], copy[j]);
            }
        }
        vector<Item> items;
        for (size_t i = 0; i < copy.size(); ++i) items.push_back(copy[i].item);
        return items;
    }

    struct Entry {
        Key key;
        unsigned long order;
        Item item;
    };

    vector<Entry> heap_;
    unsigned long pushes_ = 0;

    static bool before(const Entry& a, const Entry& b) {
        if (a.key < b.key) return true;
        if (b.key < a.key) return false;
        return a.order < b.order;
    }

    void siftUp(size_t index) {
        while (index > 0) {
            size_t parent = (index - 1) / 2;
            if (!before(heap_[index], heap_[parent])) break;
            swap(heap_[parent], heap_[index]);
            index = parent;
        }
    }

    void siftDown(size_t index) {
        const size_t size = heap_.size();
        while (true) {
            size_t left = 2 * index + 1;
            size_t right = left + 1;
            size_t best = index;
            if (left < size && before(heap_[left], heap_[best])) best = left;
            if (right < size && before(heap_[right], heap_[best])) best = right;
            if (best == index) return;
            swap(heap_[index], heap_[best]);
            index = best;
        }
    }
};

template <typename Item>
class FifoQueue {
public:
    FifoQueue() : slots_(8), head_(0), count_(0) {}

    void push(const Item& item) {
        if (count_ == slots_.size()) grow();
        size_t tail = (head_ + count_) % slots_.size();
        slots_[tail] = item;
        ++count_;
    }

    Item pop() {
        Item item = slots_[head_];
        head_ = (head_ + 1) % slots_.size();
        --count_;
        return item;
    }

    bool empty() const { return count_ == 0; }
    size_t size() const { return count_; }

private:
    vector<Item> slots_;
    size_t head_;
    size_t count_;

    void grow() {
        vector<Item> bigger(slots_.size() * 2);
        for (size_t i = 0; i < count_; ++i) bigger[i] = slots_[(head_ + i) % slots_.size()];
        slots_.swap(bigger);
        head_ = 0;
    }
};

class PatientIndex {
public:
    PatientIndex() : buckets_(64), count_(0) {}

    void insert(int pid, Patient* patient) {
        vector<pair<int, Patient*>>& bucket = buckets_[bucketFor(pid)];
        for (size_t i = 0; i < bucket.size(); ++i) {
            if (bucket[i].first == pid) {
                bucket[i].second = patient;
                return;
            }
        }
        bucket.push_back(make_pair(pid, patient));
        ++count_;
    }

    Patient* find(int pid) const {
        const vector<pair<int, Patient*>>& bucket = buckets_[bucketFor(pid)];
        for (size_t i = 0; i < bucket.size(); ++i) {
            if (bucket[i].first == pid) return bucket[i].second;
        }
        return nullptr;
    }

private:
    vector<vector<pair<int, Patient*>>> buckets_;
    size_t count_;

    size_t bucketFor(int pid) const {
        return static_cast<size_t>(pid < 0 ? -pid : pid) % buckets_.size();
    }
};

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
    TreatmentBay(int id, Zone zone) : id(id), zone(zone) {}

    int id;
    Zone zone;
    BayStatus status = BAY_FREE;
    int patientId = -1;
    int remaining = 0;
};

struct Clinician {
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

class ERSimulator {
public:
    void configure(int resus, int acute, int fast, int nurses, int physicians,
                   int escThreshold, int breakEvery, int breakLen);

    void addEvent(const Event& event);
    void run();
    bool runStep();

    bool finished() const;
    Patient* patient(int pid) { return index_.find(pid); }
    const PriorityQueue<WaitKey, int>& zoneQueue(Zone zone) const { return zoneQueues_[zone]; }

    double occupied(Zone zone) const { return occupiedMinutes_[zone]; }
    double busyMinutes(ClinicianRole role) const;
    int baysIn(Zone zone) const { return baysInZone_[zone]; }
    int nurseCount() const { return (int)(nurses.size()); }
    int docCount() const { return (int)(physicians.size()); }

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

    PriorityQueue<int, Event> events_;
    vector<unique_ptr<Patient>> patients;
    PatientIndex index_;
    vector<TreatmentBay> bays;
    vector<Clinician> nurses;
    vector<Clinician> physicians;
    PriorityQueue<WaitKey, int> zoneQueues_[ZONE_COUNT];
    FifoQueue<int> triageQueue_;
    vector<Patient*> completed;
    vector<string> logLines;
    vector<string> stepLines;
    int baysInZone_[ZONE_COUNT] = {0, 0, 0};
    double occupiedMinutes_[ZONE_COUNT] = {0, 0, 0};
    double nurseBusyMinutes_ = 0;
    double physicianBusyMinutes_ = 0;
    int escalated = 0;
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
    for (int i = 0; i < resus; ++i) bays.push_back(TreatmentBay(nextBayId++, RESUS));
    for (int i = 0; i < acute; ++i) bays.push_back(TreatmentBay(nextBayId++, ACUTE));
    for (int i = 0; i < fast; ++i) bays.push_back(TreatmentBay(nextBayId++, FAST));
    for (int i = 1; i <= nurseN; ++i) nurses.push_back(Clinician(i, TRIAGE_NURSE));
    for (int i = 1; i <= docN; ++i) physicians.push_back(Clinician(i, PHYSICIAN));
}

void ERSimulator::addEvent(const Event& event) {
    events_.push(event.ts, event);
}

bool ERSimulator::finished() const {
    if (!events_.empty()) return false;
    for (size_t i = 0; i < patients.size(); ++i) {
        PatientStatus status = patients[i]->status;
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
    for (size_t i = 0; i < bays.size(); ++i) {
        if (bays[i].status == BAY_OCCUPIED) occupiedMinutes_[bays[i].zone] += 1;
    }
    for (size_t i = 0; i < nurses.size(); ++i) {
        if (nurses[i].status == BUSY) nurseBusyMinutes_ += 1;
    }
    for (size_t i = 0; i < physicians.size(); ++i) {
        if (physicians[i].status == BUSY) physicianBusyMinutes_ += 1;
    }
    return true;
}

void ERSimulator::log(const string& line) {
    logLines.push_back(line);
    stepLines.push_back(line);
}

void ERSimulator::doCompletions() {
    for (size_t i = 0; i < patients.size(); ++i) {
        if (patients[i]->status == IN_TRIAGE) ++patients[i]->serviceTriage_;
    }

    for (size_t i = 0; i < nurses.size(); ++i) {
        Clinician& nurse = nurses[i];
        if (nurse.status != BUSY) {
            tickClinician(nurse, breakInterval_, breakDuration_);
            continue;
        }
        int pid = nurse.patientId;
        if (tickClinician(nurse, breakInterval_, breakDuration_)) {
            Patient* patient = index_.find(pid);
            if (patient != nullptr && patient->status == IN_TRIAGE) {
                patient->status = WAITING_BAY;
                log(to_string(clock) + " triage done: " + to_string(pid));
            }
        }
    }

    for (size_t i = 0; i < bays.size(); ++i) {
        TreatmentBay& bay = bays[i];
        if (bay.status == BAY_CLEANING) {
            --bay.remaining;
            if (bay.remaining <= 0) { bay.status = BAY_FREE; bay.patientId = -1; bay.remaining = 0; };
            continue;
        }
        if (bay.status != BAY_OCCUPIED) continue;

        Patient* patient = index_.find(bay.patientId);
        if (patient == nullptr) {
            { bay.status = BAY_FREE; bay.patientId = -1; bay.remaining = 0; };
            continue;
        }
        if (patient->status == IN_DIAGNOSTICS) {
            ++patient->serviceDiagnostics_;
            --patient->diagnosticsRemaining;
            if (patient->diagnosticsRemaining <= 0) {
                patient->status = IN_TREATMENT;
                log(to_string(clock) + " diagnostics done: " + to_string(patient->pid));
            }
            continue;
        }
        ++patient->serviceTreatment_;
        --patient->treatLeft;
        --bay.remaining;
        if (patient->treatLeft <= 0) discharge(*patient);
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
    for (size_t i = 0; i < patients.size(); ++i) {
        Patient& patient = *patients[i];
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
    for (int z = 0; z < ZONE_COUNT; ++z) zoneQueues_[z] = PriorityQueue<WaitKey, int>();
    for (size_t i = 0; i < patients.size(); ++i) {
        Patient& patient = *patients[i];
        if (patient.status != WAITING_BAY) continue;
        WaitKey key;
        key.negScore = -score(patient, clock, escThreshold);
        key.arrival = patient.arrival;
        key.pid = patient.pid;
        zoneQueues_[patient.zone].push(key, patient.pid);
    }
}

void ERSimulator::assign() {
    while (true) {
        Clinician* nurse = nullptr;
        for (size_t i = 0; i < nurses.size(); ++i) {
            if (nurses[i].status == AVAILABLE) {
                nurse = &nurses[i];
                break;
            }
        }
        if (nurse == nullptr || triageQueue_.empty()) break;
        int pid = triageQueue_.pop();
        Patient* patient = index_.find(pid);
        if (patient == nullptr || patient->status != WAITING_TRIAGE) continue;
        patient->status = IN_TRIAGE;
        patient->triageTime = clock;
        patient->triageRemaining = TRIAGE_DURATION;
        { nurse->status = BUSY; nurse->busyRemaining = TRIAGE_DURATION; nurse->patientId = pid; };
        log(to_string(clock) + " triage start: " + to_string(pid) + " nurse " + to_string(nurse->id));
    }

    for (int z = 0; z < ZONE_COUNT; ++z) {
        while (true) {
            Zone zone = (Zone)(z);
            int pid = -1;
            while (!zoneQueues_[z].empty()) {
                int candidate = zoneQueues_[z].peek() != nullptr ? *zoneQueues_[z].peek() : -1;
                Patient* patient = index_.find(candidate);
                if (patient == nullptr || patient->status != WAITING_BAY) {
                    zoneQueues_[z].pop();
                    continue;
                }
                pid = candidate;
                break;
            }
            if (pid < 0) break;

            Patient* patient = index_.find(pid);
            TreatmentBay* bay = freeBayFor(zone, patient->esi);
            if (bay == nullptr) break;
            Clinician* physician = freeDoc();
            if (physician == nullptr) break;

            zoneQueues_[z].pop();
            patient->status = IN_TREATMENT;
            patient->bayTime = clock;
            patient->treatLeft = patient->treatLen;
            { bay->status = BAY_OCCUPIED; bay->patientId = pid; bay->remaining = patient->treatLen; };
            { physician->status = BUSY; physician->busyRemaining = patient->treatLen; physician->patientId = pid; };
            log(to_string(clock) + " bay " + to_string(bay->id) + " " +
                zoneName(bay->zone) + ": patient " + to_string(pid) + " physician " + to_string(physician->id));
        }
    }
}

TreatmentBay* ERSimulator::freeBayFor(Zone zone, int esi) {
    for (size_t i = 0; i < bays.size(); ++i) {
        if (bays[i].zone == zone && bays[i].status == BAY_FREE) return &bays[i];
    }
    if (zone == RESUS && esi == 1) {
        for (size_t i = 0; i < bays.size(); ++i) {
            if (bays[i].zone == ACUTE && bays[i].status == BAY_FREE) return &bays[i];
        }
    }
    return nullptr;
}

Clinician* ERSimulator::freeDoc() {
    for (size_t i = 0; i < physicians.size(); ++i) {
        if (physicians[i].status == AVAILABLE) return &physicians[i];
    }
    return nullptr;
}

void ERSimulator::arrive(int pid, int esi, Zone zone, int maxWait, int treatment) {
    unique_ptr<Patient> patient(new Patient(pid, esi, zone, maxWait, treatment, clock));
    index_.insert(pid, patient.get());
    patients.push_back(move(patient));
    Patient* stored = patients.back().get();
    log(to_string(clock) + " arrival: " + to_string(pid) + " ESI " + to_string(esi) + " " + zoneName(zone));
    if (esi == 1) {
        stored->status = WAITING_BAY;   // ESI 1 bypasses triage
    } else {
        stored->status = WAITING_TRIAGE;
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
    completed.push_back(&patient);
    for (size_t i = 0; i < bays.size(); ++i) {
        if (bays[i].patientId == patient.pid) { bays[i].status = BAY_CLEANING; bays[i].patientId = -1; bays[i].remaining = CLEANING_DURATION; };
    }
    for (size_t i = 0; i < physicians.size(); ++i) {
        if (physicians[i].patientId == patient.pid) freeClinician(physicians[i]);
    }
    log(to_string(clock) + " discharged: " + to_string(patient.pid));
}

void ERSimulator::walkout(Patient& patient) {
    patient.departure = clock;
    patient.status = LEFT_LWBS;
    completed.push_back(&patient);
    log(to_string(clock) + " left without being seen: " + to_string(patient.pid));
}

void ERSimulator::freeClinician(Clinician& clinician) {
    { clinician.status = AVAILABLE; clinician.busyRemaining = 0; clinician.patientId = -1; };
    if (breakInterval_ > 0) {
    }
}

double ERSimulator::busyMinutes(ClinicianRole role) const {
    return role == TRIAGE_NURSE ? nurseBusyMinutes_ : physicianBusyMinutes_;
}

int ERSimulator::waitingCount() const {
    int count = 0;
    for (size_t i = 0; i < patients.size(); ++i) {
        PatientStatus status = patients[i]->status;
        if (status == WAITING_TRIAGE || status == WAITING_BAY) ++count;
    }
    return count;
}

int ERSimulator::activeCount() const {
    int count = 0;
    for (size_t i = 0; i < patients.size(); ++i) {
        PatientStatus status = patients[i]->status;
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

        vector<string> lines;
        string raw;
        while (getline(file, raw)) {
            size_t comment = raw.find('#');
            if (comment != string::npos) raw = raw.substr(0, comment);
            string line = trim(raw);
            if (!line.empty()) lines.push_back(line);
        }

        size_t position = 0;
        auto next = [&]() -> string {
            if (position >= lines.size()) throw runtime_error("the input file ended early");
            return lines[position++];
        };

        int resus, acute, fast, nurses, physicians;
        istringstream capacity(next());
        capacity >> resus >> acute >> fast >> nurses >> physicians;

        int threshold, breakEvery, breakLen;
        istringstream parameters(next());
        parameters >> threshold >> breakEvery >> breakLen;

        simulator.configure(resus, acute, fast, nurses, physicians, threshold, breakEvery, breakLen);

        if (physicians <= 0) throw runtime_error("the configuration needs at least one physician");

        int eventCount = stoi(next());
        for (int i = 0; i < eventCount; ++i) {
            istringstream parts(next());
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
                simulator.addEvent(Event{'A', ts, pid, esi, maxWait, treatment, 0, arrivalZone});
            } else if (code == "D") {
                int ts, pid, duration;
                parts >> ts >> pid >> duration;
                if (ts < 1) throw runtime_error("event at timestep 0: timesteps start at 1");
                simulator.addEvent(Event{'D', ts, pid, 0, 0, 0, duration, ACUTE});
            } else if (code == "L") {
                int ts, pid;
                parts >> ts >> pid;
                if (ts < 1) throw runtime_error("event at timestep 0: timesteps start at 1");
                simulator.addEvent(Event{'L', ts, pid, 0, 0, 0, 0, ACUTE});
            } else {
                throw runtime_error("unknown event code: " + code);
            }
        }
    }

    static vector<string> records(const ERSimulator& simulator) {
        vector<Patient*> records = simulator.completed;
        sort(records.begin(), records.end(), [](Patient* a, Patient* b) {
            if (a->departure != b->departure) return a->departure < b->departure;
            return a->pid < b->pid;
        });
        vector<string> lines;
        for (size_t i = 0; i < records.size(); ++i) {
            Patient& patient = *records[i];
            lines.push_back(to_string(patient.departure) + " " + to_string(patient.pid) +
                            " " + to_string(patient.esi) + " " + to_string(patient.arrival) + " " +
                            to_string(waitingTime(patient)) + " " + to_string(serviceTime(patient)) + " " +
                            statusName(patient.status));
        }
        return lines;
    }

    static vector<string> summary(const ERSimulator& sim) {
        const vector<Patient*>& records = sim.completed;
        int total = (int)records.size(), discharged = 0, lwbs = 0;
        int perEsi[6] = {0};
        double waitSum[6] = {0}, waitTotal = 0, serviceTotal = 0;
        for (size_t i = 0; i < records.size(); ++i) {
            Patient& p = *records[i];
            (p.status == DISCHARGED ? discharged : lwbs) += 1;
            perEsi[p.esi] += 1;
            waitSum[p.esi] += waitingTime(p);
            waitTotal += waitingTime(p);
            serviceTotal += serviceTime(p);
        }
        double minutes = sim.clock > 0 ? sim.clock : 1;
        vector<string> lines;
        lines.push_back("=== SUMMARY ===");
        string counts;
        for (int e = 1; e <= 5; ++e) counts += (e > 1 ? string(", ") : string("")) + "ESI " + to_string(e) + ": " + to_string(perEsi[e]);
        lines.push_back("Patients: " + to_string(total) + "  (" + counts + ")");
        lines.push_back("Discharged: " + to_string(discharged) + ", Left_LWBS: " + to_string(lwbs));
        string perLevel;
        for (int e = 1; e <= 5; ++e) {
            perLevel += (e > 1 ? string(", ") : string("")) + to_string(e) + ": " +
                        (perEsi[e] ? oneDecimal(waitSum[e] / perEsi[e]) : "-");
        }
        lines.push_back("Waiting time: average " + oneDecimal(total ? waitTotal / total : 0) +
                        ", by ESI " + perLevel);
        lines.push_back("Service time: average " + oneDecimal(total ? serviceTotal / total : 0));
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
        lines.push_back("Bay utilization: " + zones + ", overall " +
                        oneDecimal(bayCount ? occupied / (bayCount * minutes) * 100.0 : 0) + "%");
        double nurse = sim.nurseCount() ? sim.busyMinutes(TRIAGE_NURSE) / (sim.nurseCount() * minutes) * 100.0 : 0.0;
        double doc = sim.docCount() ? sim.busyMinutes(PHYSICIAN) / (sim.docCount() * minutes) * 100.0 : 0.0;
        lines.push_back("Clinician utilization: nurses " + oneDecimal(nurse) + "%, physicians " + oneDecimal(doc) + "%");
        lines.push_back("Escalated: " + to_string(sim.escalated) + " patient(s), LWBS rate " +
                        oneDecimal(total ? (double)lwbs / total * 100.0 : 0) + "%");
        return lines;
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
            Zone zone = (Zone)(z);
            cout << "  " << zoneName(zone) << ":";
            bool any = false;
            for (size_t i = 0; i < simulator.bays.size(); ++i) {
                const TreatmentBay& bay = simulator.bays[i];
                if (bay.zone != zone) continue;
                any = true;
                cout << "  bay " << bay.id << " ";
                if (bay.status == BAY_FREE) cout << "Free";
                else if (bay.status == BAY_CLEANING) cout << "Cleaning(" << bay.remaining << ")";
                else cout << "P" << bay.patientId << "(" << bay.remaining << ")";
            }
            if (!any) cout << "  none";
            cout << "\n";
        }

        cout << "Waiting queues:\n";
        for (int z = 0; z < ZONE_COUNT; ++z) {
            Zone zone = (Zone)(z);
            cout << "  " << zoneName(zone) << ":";
            vector<int> waiting = simulator.zoneQueue(zone).sortedItems();
            if (waiting.empty()) {
                cout << "  empty";
            } else {
                int shown = 0;
                for (size_t i = 0; i < waiting.size() && shown < 3; ++i, ++shown) {
                    Patient* patient = simulator.patient(waiting[i]);
                    if (patient != nullptr) cout << "  " << patient->pid << " score "
                        << score(*patient, simulator.clock, simulator.escThreshold);
                }
            }
            cout << "\n";
        }

        cout << "Clinicians:\n";
        showClinicians("  nurses", simulator.nurses);
        showClinicians("  physicians", simulator.physicians);

        cout << "This minute:\n";
        if (simulator.stepLines.empty()) cout << "  nothing\n";
        for (size_t i = 0; i < simulator.stepLines.size(); ++i) {
            cout << "  " << simulator.stepLines[i] << "\n";
        }
    }

    void showClinicians(const string& label, const vector<Clinician>& clinicians) {
        cout << label << ":";
        for (size_t i = 0; i < clinicians.size(); ++i) {
            const Clinician& clinician = clinicians[i];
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

    vector<string> summary = IOManager::summary(simulator);
    vector<string> fileLines = IOManager::records(simulator);
    fileLines.push_back("");
    fileLines.insert(fileLines.end(), summary.begin(), summary.end());

    ofstream out(outputPath);
    if (!out) {
        cerr << "error: could not write " << outputPath << "\n";
        return 1;
    }
    for (size_t i = 0; i < fileLines.size(); ++i) out << fileLines[i] << "\n";

    for (size_t i = 0; i < summary.size(); ++i) cout << summary[i] << "\n";
    cout << "\nFull log written to " << outputPath << "\n";
    return 0;
}

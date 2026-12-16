// Hospital Emergency Room & Triage Flow Simulator
// Build: g++ -std=c++17 -O2 -o er_sim main.cpp
// Run:   ./er_sim sample_input.txt  [--interactive]  [--output output.txt]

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

private:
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

class Patient {
public:
Patient(int pid, int esi, Zone zone, int maxWait, int treatmentDuration, int arrival)
        : pid_(pid), esi_(esi), zone_(zone), maxWait_(maxWait),
          treatmentDuration_(treatmentDuration), arrival_(arrival) {}

    int pid() const { return pid_; }
    int esi() const { return esi_; }
    Zone zone() const { return zone_; }
    int maxWait() const { return maxWait_; }
    int treatmentDuration() const { return treatmentDuration_; }
    int arrival() const { return arrival_; }

    int triageTime() const { return triageTime_; }
    int bayTime() const { return bayTime_; }
    int departure() const { return departure_; }
    PatientStatus status() const { return status_; }
    void setStatus(PatientStatus status) { status_ = status; }

    void setTriageTime(int ts) { triageTime_ = ts; }
    void setBayTime(int ts) { bayTime_ = ts; }
    void setDeparture(int ts) { departure_ = ts; }

    int triageRemaining() const { return triageRemaining_; }
    void setTriageRemaining(int value) { triageRemaining_ = value; }
    void tickTriage() { --triageRemaining_; }

    int diagnosticsRemaining() const { return diagnosticsRemaining_; }
    void setDiagnosticsRemaining(int value) { diagnosticsRemaining_ = value; }
    void tickDiagnostics() { --diagnosticsRemaining_; }

    int treatmentRemaining() const { return treatmentRemaining_; }
    void setTreatmentRemaining(int value) { treatmentRemaining_ = value; }
    void tickTreatment() { --treatmentRemaining_; }

    void addTriageService() { ++serviceTriage_; }
    void addDiagnosticsService() { ++serviceDiagnostics_; }
    void addTreatmentService() { ++serviceTreatment_; }
    int serviceTime() const { return serviceTriage_ + serviceDiagnostics_ + serviceTreatment_; }

    int priorityScore(int now, int escalationThreshold) const {
        int steps = escalationThreshold > 0 ? (now - arrival_) / escalationThreshold : 0;
        return (6 - esi_) * 100 + ESCALATION_ALPHA * steps;
    }

    bool escalated() const { return escalated_; }
    void setEscalated() { escalated_ = true; }

    int waitingTime() const {
        if (status_ == LEFT_LWBS) return departure_ - arrival_;
        return bayTime_ - arrival_;
    }

private:
int pid_;
    int esi_;
    Zone zone_;
    int maxWait_;
    int treatmentDuration_;
    int arrival_;
    int triageTime_ = 0;
    int bayTime_ = 0;
    int departure_ = 0;
    PatientStatus status_ = WAITING_TRIAGE;
    int triageRemaining_ = 0;
    int diagnosticsRemaining_ = 0;
    int treatmentRemaining_ = 0;
    int serviceTriage_ = 0;
    int serviceDiagnostics_ = 0;
    int serviceTreatment_ = 0;
    bool escalated_ = false;
};

class TreatmentBay {
public:
TreatmentBay() : id_(0), zone_(RESUS), status_(BAY_FREE), patientId_(-1), remaining_(0) {}

    TreatmentBay(int id, Zone zone) : id_(id), zone_(zone), status_(BAY_FREE), patientId_(-1), remaining_(0) {}

    int id() const { return id_; }
    Zone zone() const { return zone_; }
    BayStatus status() const { return status_; }
    int patientId() const { return patientId_; }
    int remaining() const { return remaining_; }

    void occupy(int pid, int duration) {
        status_ = BAY_OCCUPIED;
        patientId_ = pid;
        remaining_ = duration;
    }
    void tick() { --remaining_; }
    void startCleaning() {
        status_ = BAY_CLEANING;
        patientId_ = -1;
        remaining_ = CLEANING_DURATION;
    }
    void free() {
        status_ = BAY_FREE;
        patientId_ = -1;
        remaining_ = 0;
    }

private:
int id_;
    Zone zone_;
    BayStatus status_;
    int patientId_;
    int remaining_;
};

class Clinician {
public:
Clinician() : id_(0), role_(TRIAGE_NURSE), status_(AVAILABLE), busyRemaining_(0),
                  handled_(0), breakRemaining_(0), patientId_(-1) {}

    Clinician(int id, ClinicianRole role) : id_(id), role_(role), status_(AVAILABLE), busyRemaining_(0),
          handled_(0), breakRemaining_(0), patientId_(-1) {}

    int id() const { return id_; }
    ClinicianRole role() const { return role_; }
    ClinicianStatus status() const { return status_; }
    int busyRemaining() const { return busyRemaining_; }

    int patientId() const { return patientId_; }

    bool isAvailable() const { return status_ == AVAILABLE; }

    void startWork(int pid, int duration) {
        status_ = BUSY;
        busyRemaining_ = duration;
        patientId_ = pid;
    }

    void release() {
        status_ = AVAILABLE;
        busyRemaining_ = 0;
        patientId_ = -1;
    }

    bool tick(int breakInterval, int breakDuration) {
        if (status_ == ON_BREAK) {
            --breakRemaining_;
            if (breakRemaining_ <= 0) {
                status_ = AVAILABLE;
                breakRemaining_ = 0;
            }
            return false;
        }
        if (status_ != BUSY) return false;
        --busyRemaining_;
        if (busyRemaining_ > 0) return false;
        status_ = AVAILABLE;
        patientId_ = -1;
        ++handled_;
        if (breakInterval > 0 && handled_ >= breakInterval) {
            handled_ = 0;
            status_ = ON_BREAK;
            breakRemaining_ = breakDuration;
        }
        return true;
    }

private:
int id_;
    ClinicianRole role_;
    ClinicianStatus status_;
    int busyRemaining_;
    int handled_;
    int breakRemaining_;
    int patientId_;
};

class ERSimulator;

class Event {
public:
explicit Event(int ts) : ts_(ts) {}
    virtual ~Event() {}
    int ts() const { return ts_; }
    virtual void execute(ERSimulator& simulator) = 0;

private:
int ts_;
};

class ArrivalEvent : public Event {
public:
ArrivalEvent(int ts, int pid, int esi, Zone zone, int maxWait, int treatment)
        : Event(ts), pid_(pid), esi_(esi), zone_(zone), maxWait_(maxWait), treatment_(treatment) {}
    void execute(ERSimulator& simulator) override;
    int pid() const { return pid_; }
    int esi() const { return esi_; }
    Zone zone() const { return zone_; }
    int maxWait() const { return maxWait_; }
    int treatment() const { return treatment_; }

private:
int pid_;
    int esi_;
    Zone zone_;
    int maxWait_;
    int treatment_;
};

class DiagnosticEvent : public Event {
public:
DiagnosticEvent(int ts, int pid, int duration) : Event(ts), pid_(pid), duration_(duration) {}
    void execute(ERSimulator& simulator) override;
    int pid() const { return pid_; }
    int duration() const { return duration_; }

private:
int pid_;
    int duration_;
};

class LeaveEvent : public Event {
public:
LeaveEvent(int ts, int pid) : Event(ts), pid_(pid) {}
    void execute(ERSimulator& simulator) override;
    int pid() const { return pid_; }

private:
int pid_;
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
                   int escalationThreshold, int breakInterval, int breakDuration);

    void addEvent(Event* event);
    void run();
    bool runStep();

    int clock() const { return clock_; }
    bool finished() const;
    const vector<string>& logLines() const { return logLines_; }
    const vector<string>& stepLines() const { return stepLines_; }
    const vector<Patient*>& completed() const { return completed_; }
    const vector<unique_ptr<Patient>>& patients() const { return patients_; }
    Patient* patient(int pid) { return index_.find(pid); }
    const vector<TreatmentBay>& bays() const { return bays_; }
    const vector<Clinician>& nurses() const { return nurses_; }
    const vector<Clinician>& physicians() const { return physicians_; }
    const PriorityQueue<WaitKey, int>& zoneQueue(Zone zone) const { return zoneQueues_[zone]; }

    int escalatedCount() const { return escalated_; }
    double occupiedMinutes(Zone zone) const { return occupiedMinutes_[zone]; }
    double busyMinutes(ClinicianRole role) const;
    int totalMinutes() const { return clock_; }
    int baysIn(Zone zone) const { return baysInZone_[zone]; }
    int escalationThreshold() const { return escalationThreshold_; }
    int nurseCount() const { return static_cast<int>(nurses_.size()); }
    int physicianCount() const { return static_cast<int>(physicians_.size()); }

    void arrive(int pid, int esi, Zone zone, int maxWait, int treatment);
    void startDiagnostics(int pid, int duration);
    void leave(int pid);

    int waitingCount() const;
    int activeCount() const;

private:
Event* nextEvent() {
        Event** slot = events_.peekMutable();
        return slot == nullptr ? nullptr : *slot;
    }
    void processCompletions();
    void processEvents();
    void processEscalationsAndWalkouts();
    void assignResources();
    void rebuildZoneQueues();
    void log(const string& line);
    void discharge(Patient& patient);
    void walkout(Patient& patient);
    void finishClinician(Clinician& clinician);
    TreatmentBay* freeBayFor(Zone zone, int esi);
    Clinician* freePhysician();

    int clock_ = 0;
    int escalationThreshold_ = 15;
    int breakInterval_ = 5;
    int breakDuration_ = 3;

    PriorityQueue<int, Event*> events_;
    vector<unique_ptr<Event>> ownedEvents_;
    vector<unique_ptr<Patient>> patients_;
    PatientIndex index_;
    vector<TreatmentBay> bays_;
    vector<Clinician> nurses_;
    vector<Clinician> physicians_;
    PriorityQueue<WaitKey, int> zoneQueues_[ZONE_COUNT];
    FifoQueue<int> triageQueue_;
    vector<Patient*> completed_;
    vector<string> logLines_;
    vector<string> stepLines_;
    int baysInZone_[ZONE_COUNT] = {0, 0, 0};
    double occupiedMinutes_[ZONE_COUNT] = {0, 0, 0};
    double nurseBusyMinutes_ = 0;
    double physicianBusyMinutes_ = 0;
    int escalated_ = 0;
};

void ERSimulator::configure(int resus, int acute, int fast, int nurses, int physicians,
                                   int escalationThreshold, int breakInterval, int breakDuration) {
    escalationThreshold_ = escalationThreshold;
    breakInterval_ = breakInterval;
    breakDuration_ = breakDuration;
    baysInZone_[RESUS] = resus;
    baysInZone_[ACUTE] = acute;
    baysInZone_[FAST] = fast;
    int nextBayId = 1;
    for (int i = 0; i < resus; ++i) bays_.push_back(TreatmentBay(nextBayId++, RESUS));
    for (int i = 0; i < acute; ++i) bays_.push_back(TreatmentBay(nextBayId++, ACUTE));
    for (int i = 0; i < fast; ++i) bays_.push_back(TreatmentBay(nextBayId++, FAST));
    for (int i = 1; i <= nurses; ++i) nurses_.push_back(Clinician(i, TRIAGE_NURSE));
    for (int i = 1; i <= physicians; ++i) physicians_.push_back(Clinician(i, PHYSICIAN));
}

void ERSimulator::addEvent(Event* event) {
    ownedEvents_.emplace_back(event);
    events_.push(event->ts(), event);
}

bool ERSimulator::finished() const {
    if (!events_.empty()) return false;
    for (size_t i = 0; i < patients_.size(); ++i) {
        PatientStatus status = patients_[i]->status();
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
    ++clock_;
    stepLines_.clear();
    processCompletions();
    processEvents();
    processEscalationsAndWalkouts();
    assignResources();
    for (size_t i = 0; i < bays_.size(); ++i) {
        if (bays_[i].status() == BAY_OCCUPIED) occupiedMinutes_[bays_[i].zone()] += 1;
    }
    for (size_t i = 0; i < nurses_.size(); ++i) {
        if (nurses_[i].status() == BUSY) nurseBusyMinutes_ += 1;
    }
    for (size_t i = 0; i < physicians_.size(); ++i) {
        if (physicians_[i].status() == BUSY) physicianBusyMinutes_ += 1;
    }
    return true;
}

void ERSimulator::log(const string& line) {
    logLines_.push_back(line);
    stepLines_.push_back(line);
}

void ERSimulator::processCompletions() {
    for (size_t i = 0; i < patients_.size(); ++i) {
        if (patients_[i]->status() == IN_TRIAGE) patients_[i]->addTriageService();
    }

    for (size_t i = 0; i < nurses_.size(); ++i) {
        Clinician& nurse = nurses_[i];
        if (nurse.status() != BUSY) {
            nurse.tick(breakInterval_, breakDuration_);
            continue;
        }
        int pid = nurse.patientId();
        if (nurse.tick(breakInterval_, breakDuration_)) {
            Patient* patient = index_.find(pid);
            if (patient != nullptr && patient->status() == IN_TRIAGE) {
                patient->setStatus(WAITING_BAY);
                log(to_string(clock_) + " triage done: " + to_string(pid));
            }
        }
    }

    for (size_t i = 0; i < bays_.size(); ++i) {
        TreatmentBay& bay = bays_[i];
        if (bay.status() == BAY_CLEANING) {
            bay.tick();
            if (bay.remaining() <= 0) bay.free();
            continue;
        }
        if (bay.status() != BAY_OCCUPIED) continue;

        Patient* patient = index_.find(bay.patientId());
        if (patient == nullptr) {
            bay.free();
            continue;
        }
        if (patient->status() == IN_DIAGNOSTICS) {
            patient->addDiagnosticsService();
            patient->tickDiagnostics();
            if (patient->diagnosticsRemaining() <= 0) {
                patient->setStatus(IN_TREATMENT);
                log(to_string(clock_) + " diagnostics done: " + to_string(patient->pid()));
            }
            continue;
        }
        patient->addTreatmentService();
        patient->tickTreatment();
        bay.tick();
        if (patient->treatmentRemaining() <= 0) discharge(*patient);
    }
}

void ERSimulator::processEvents() {
    while (!events_.empty() && nextEvent()->ts() == clock_) {
        Event* event = events_.pop();
        event->execute(*this);
    }
}

void ERSimulator::processEscalationsAndWalkouts() {
    for (size_t i = 0; i < patients_.size(); ++i) {
        Patient& patient = *patients_[i];
        if (patient.status() != WAITING_TRIAGE && patient.status() != WAITING_BAY) continue;
        int waited = clock_ - patient.arrival();
        if (!patient.escalated() && escalationThreshold_ > 0 && waited >= escalationThreshold_) {
            patient.setEscalated();
            ++escalated_;
            log(to_string(clock_) + " escalated: " + to_string(patient.pid()) +
                " (waiting " + to_string(waited) + ")");
        }
        if (patient.esi() >= 3 && waited > patient.maxWait()) walkout(patient);
    }
    rebuildZoneQueues();
}

void ERSimulator::rebuildZoneQueues() {
    for (int z = 0; z < ZONE_COUNT; ++z) zoneQueues_[z] = PriorityQueue<WaitKey, int>();
    for (size_t i = 0; i < patients_.size(); ++i) {
        Patient& patient = *patients_[i];
        if (patient.status() != WAITING_BAY) continue;
        WaitKey key;
        key.negScore = -patient.priorityScore(clock_, escalationThreshold_);
        key.arrival = patient.arrival();
        key.pid = patient.pid();
        zoneQueues_[patient.zone()].push(key, patient.pid());
    }
}

void ERSimulator::assignResources() {
    while (true) {
        Clinician* nurse = nullptr;
        for (size_t i = 0; i < nurses_.size(); ++i) {
            if (nurses_[i].isAvailable()) {
                nurse = &nurses_[i];
                break;
            }
        }
        if (nurse == nullptr || triageQueue_.empty()) break;
        int pid = triageQueue_.pop();
        Patient* patient = index_.find(pid);
        if (patient == nullptr || patient->status() != WAITING_TRIAGE) continue;
        patient->setStatus(IN_TRIAGE);
        patient->setTriageTime(clock_);
        patient->setTriageRemaining(TRIAGE_DURATION);
        nurse->startWork(pid, TRIAGE_DURATION);
        log(to_string(clock_) + " triage start: " + to_string(pid) + " nurse " + to_string(nurse->id()));
    }

    for (int z = 0; z < ZONE_COUNT; ++z) {
        while (true) {
            Zone zone = static_cast<Zone>(z);
            int pid = -1;
            while (!zoneQueues_[z].empty()) {
                int candidate = zoneQueues_[z].peek() != nullptr ? *zoneQueues_[z].peek() : -1;
                Patient* patient = index_.find(candidate);
                if (patient == nullptr || patient->status() != WAITING_BAY) {
                    zoneQueues_[z].pop();
                    continue;
                }
                pid = candidate;
                break;
            }
            if (pid < 0) break;

            Patient* patient = index_.find(pid);
            TreatmentBay* bay = freeBayFor(zone, patient->esi());
            if (bay == nullptr) break;
            Clinician* physician = freePhysician();
            if (physician == nullptr) break;

            zoneQueues_[z].pop();
            patient->setStatus(IN_TREATMENT);
            patient->setBayTime(clock_);
            patient->setTreatmentRemaining(patient->treatmentDuration());
            bay->occupy(pid, patient->treatmentDuration());
            physician->startWork(pid, patient->treatmentDuration());
            log(to_string(clock_) + " bay " + to_string(bay->id()) + " " +
                zoneName(bay->zone()) + ": patient " + to_string(pid) + " physician " + to_string(physician->id()));
        }
    }
}

TreatmentBay* ERSimulator::freeBayFor(Zone zone, int esi) {
    for (size_t i = 0; i < bays_.size(); ++i) {
        if (bays_[i].zone() == zone && bays_[i].status() == BAY_FREE) return &bays_[i];
    }
    if (zone == RESUS && esi == 1) {
        for (size_t i = 0; i < bays_.size(); ++i) {
            if (bays_[i].zone() == ACUTE && bays_[i].status() == BAY_FREE) return &bays_[i];
        }
    }
    return nullptr;
}

Clinician* ERSimulator::freePhysician() {
    for (size_t i = 0; i < physicians_.size(); ++i) {
        if (physicians_[i].isAvailable()) return &physicians_[i];
    }
    return nullptr;
}

void ERSimulator::arrive(int pid, int esi, Zone zone, int maxWait, int treatment) {
    unique_ptr<Patient> patient(new Patient(pid, esi, zone, maxWait, treatment, clock_));
    index_.insert(pid, patient.get());
    patients_.push_back(move(patient));
    Patient* stored = patients_.back().get();
    log(to_string(clock_) + " arrival: " + to_string(pid) + " ESI " + to_string(esi) + " " + zoneName(zone));
    if (esi == 1) {
        stored->setStatus(WAITING_BAY);   // ESI 1 bypasses triage
    } else {
        stored->setStatus(WAITING_TRIAGE);
        triageQueue_.push(pid);
    }
}

void ERSimulator::startDiagnostics(int pid, int duration) {
    Patient* patient = index_.find(pid);
    if (patient == nullptr || patient->status() != IN_TREATMENT) {
        log(to_string(clock_) + " diagnostics ignored: " + to_string(pid));
        return;
    }
    patient->setStatus(IN_DIAGNOSTICS);
    patient->setDiagnosticsRemaining(duration);
    log(to_string(clock_) + " diagnostics start: " + to_string(pid) + " for " + to_string(duration));
}

void ERSimulator::leave(int pid) {
    Patient* patient = index_.find(pid);
    if (patient == nullptr || (patient->status() != WAITING_TRIAGE && patient->status() != WAITING_BAY)) {
        log(to_string(clock_) + " leave ignored: " + to_string(pid));
        return;
    }
    if (patient->esi() <= 2) {
        log(to_string(clock_) + " leave refused, ESI " + to_string(patient->esi()) + ": " + to_string(pid));
        return;
    }
    walkout(*patient);
}

void ERSimulator::discharge(Patient& patient) {
    patient.setDeparture(clock_);
    patient.setStatus(DISCHARGED);
    completed_.push_back(&patient);
    for (size_t i = 0; i < bays_.size(); ++i) {
        if (bays_[i].patientId() == patient.pid()) bays_[i].startCleaning();
    }
    for (size_t i = 0; i < physicians_.size(); ++i) {
        if (physicians_[i].patientId() == patient.pid()) finishClinician(physicians_[i]);
    }
    log(to_string(clock_) + " discharged: " + to_string(patient.pid()));
}

void ERSimulator::walkout(Patient& patient) {
    patient.setDeparture(clock_);
    patient.setStatus(LEFT_LWBS);
    completed_.push_back(&patient);
    log(to_string(clock_) + " left without being seen: " + to_string(patient.pid()));
}

void ERSimulator::finishClinician(Clinician& clinician) {
    clinician.release();
    if (breakInterval_ > 0) {
    }
}

double ERSimulator::busyMinutes(ClinicianRole role) const {
    return role == TRIAGE_NURSE ? nurseBusyMinutes_ : physicianBusyMinutes_;
}

int ERSimulator::waitingCount() const {
    int count = 0;
    for (size_t i = 0; i < patients_.size(); ++i) {
        PatientStatus status = patients_[i]->status();
        if (status == WAITING_TRIAGE || status == WAITING_BAY) ++count;
    }
    return count;
}

int ERSimulator::activeCount() const {
    int count = 0;
    for (size_t i = 0; i < patients_.size(); ++i) {
        PatientStatus status = patients_[i]->status();
        if (status == IN_TRIAGE || status == IN_TREATMENT || status == IN_DIAGNOSTICS) ++count;
    }
    return count;
}

void ArrivalEvent::execute(ERSimulator& simulator) {
    simulator.arrive(pid_, esi_, zone_, maxWait_, treatment_);
}


void DiagnosticEvent::execute(ERSimulator& simulator) {
    simulator.startDiagnostics(pid_, duration_);
}


void LeaveEvent::execute(ERSimulator& simulator) { simulator.leave(pid_); }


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

        int threshold, breakInterval, breakDuration;
        istringstream parameters(next());
        parameters >> threshold >> breakInterval >> breakDuration;

        simulator.configure(resus, acute, fast, nurses, physicians, threshold, breakInterval, breakDuration);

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
                simulator.addEvent(new ArrivalEvent(ts, pid, esi, arrivalZone, maxWait, treatment));
            } else if (code == "D") {
                int ts, pid, duration;
                parts >> ts >> pid >> duration;
                if (ts < 1) throw runtime_error("event at timestep 0: timesteps start at 1");
                simulator.addEvent(new DiagnosticEvent(ts, pid, duration));
            } else if (code == "L") {
                int ts, pid;
                parts >> ts >> pid;
                if (ts < 1) throw runtime_error("event at timestep 0: timesteps start at 1");
                simulator.addEvent(new LeaveEvent(ts, pid));
            } else {
                throw runtime_error("unknown event code: " + code);
            }
        }
    }

    static vector<string> patientLines(const ERSimulator& simulator) {
        vector<Patient*> records = simulator.completed();
        sort(records.begin(), records.end(), [](Patient* a, Patient* b) {
            if (a->departure() != b->departure()) return a->departure() < b->departure();
            return a->pid() < b->pid();
        });
        vector<string> lines;
        for (size_t i = 0; i < records.size(); ++i) {
            Patient& patient = *records[i];
            lines.push_back(to_string(patient.departure()) + " " + to_string(patient.pid()) +
                            " " + to_string(patient.esi()) + " " + to_string(patient.arrival()) + " " +
                            to_string(patient.waitingTime()) + " " + to_string(patient.serviceTime()) + " " +
                            statusName(patient.status()));
        }
        return lines;
    }

    static vector<string> summaryLines(const ERSimulator& sim) {
        const vector<Patient*>& records = sim.completed();
        int total = (int)records.size(), discharged = 0, lwbs = 0;
        int perEsi[6] = {0};
        double waitSum[6] = {0}, waitTotal = 0, serviceTotal = 0;
        for (size_t i = 0; i < records.size(); ++i) {
            Patient& p = *records[i];
            (p.status() == DISCHARGED ? discharged : lwbs) += 1;
            perEsi[p.esi()] += 1;
            waitSum[p.esi()] += p.waitingTime();
            waitTotal += p.waitingTime();
            serviceTotal += p.serviceTime();
        }
        double minutes = sim.totalMinutes() > 0 ? sim.totalMinutes() : 1;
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
            double percent = sim.baysIn(zone) ? sim.occupiedMinutes(zone) / (sim.baysIn(zone) * minutes) * 100.0 : 0.0;
            zones += (z ? string(", ") : string("")) + zoneName(zone) + " " + oneDecimal(percent) + "%";
            occupied += sim.occupiedMinutes(zone);
            bayCount += sim.baysIn(zone);
        }
        lines.push_back("Bay utilization: " + zones + ", overall " +
                        oneDecimal(bayCount ? occupied / (bayCount * minutes) * 100.0 : 0) + "%");
        double nurse = sim.nurseCount() ? sim.busyMinutes(TRIAGE_NURSE) / (sim.nurseCount() * minutes) * 100.0 : 0.0;
        double doc = sim.physicianCount() ? sim.busyMinutes(PHYSICIAN) / (sim.physicianCount() * minutes) * 100.0 : 0.0;
        lines.push_back("Clinician utilization: nurses " + oneDecimal(nurse) + "%, physicians " + oneDecimal(doc) + "%");
        lines.push_back("Escalated: " + to_string(sim.escalatedCount()) + " patient(s), LWBS rate " +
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
        cout << "\n===== MINUTE " << simulator.clock() << " =====\n";
        cout << "Active patients: " << simulator.activeCount() << ", waiting: " << simulator.waitingCount() << "\n";

        cout << "Bays:\n";
        for (int z = 0; z < ZONE_COUNT; ++z) {
            Zone zone = static_cast<Zone>(z);
            cout << "  " << zoneName(zone) << ":";
            bool any = false;
            for (size_t i = 0; i < simulator.bays().size(); ++i) {
                const TreatmentBay& bay = simulator.bays()[i];
                if (bay.zone() != zone) continue;
                any = true;
                cout << "  bay " << bay.id() << " ";
                if (bay.status() == BAY_FREE) cout << "Free";
                else if (bay.status() == BAY_CLEANING) cout << "Cleaning(" << bay.remaining() << ")";
                else cout << "P" << bay.patientId() << "(" << bay.remaining() << ")";
            }
            if (!any) cout << "  none";
            cout << "\n";
        }

        cout << "Waiting queues:\n";
        for (int z = 0; z < ZONE_COUNT; ++z) {
            Zone zone = static_cast<Zone>(z);
            cout << "  " << zoneName(zone) << ":";
            vector<int> waiting = simulator.zoneQueue(zone).sortedItems();
            if (waiting.empty()) {
                cout << "  empty";
            } else {
                int shown = 0;
                for (size_t i = 0; i < waiting.size() && shown < 3; ++i, ++shown) {
                    Patient* patient = simulator.patient(waiting[i]);
                    if (patient != nullptr) cout << "  " << patient->pid() << " score "
                        << patient->priorityScore(simulator.clock(), simulator.escalationThreshold());
                }
            }
            cout << "\n";
        }

        cout << "Clinicians:\n";
        printClinicians("  nurses", simulator.nurses());
        printClinicians("  physicians", simulator.physicians());

        cout << "This minute:\n";
        if (simulator.stepLines().empty()) cout << "  nothing\n";
        for (size_t i = 0; i < simulator.stepLines().size(); ++i) {
            cout << "  " << simulator.stepLines()[i] << "\n";
        }
    }

    void printClinicians(const string& label, const vector<Clinician>& clinicians) {
        cout << label << ":";
        for (size_t i = 0; i < clinicians.size(); ++i) {
            const Clinician& clinician = clinicians[i];
            cout << "  " << clinician.id() << " ";
            if (clinician.status() == AVAILABLE) cout << "Available";
            else if (clinician.status() == ON_BREAK) cout << "On_Break";
            else cout << "Busy(P" << clinician.patientId() << ")";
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

    vector<string> summary = IOManager::summaryLines(simulator);
    vector<string> fileLines = IOManager::patientLines(simulator);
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

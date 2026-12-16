// simulator.hpp
//
// The simulation engine: the clock, the timestep pipeline, the rules, and the
// three event types.

#pragma once

#include <memory>
#include <string>
#include <vector>

#include "data_structures.hpp"
#include "models.hpp"

class ERSimulator;

// ---------------------------------------------------------------------------
// Events: one per input line, each knowing its timestep.
// ---------------------------------------------------------------------------
class Event {
public:
    explicit Event(int ts) : ts_(ts) {}
    virtual ~Event() {}
    int ts() const { return ts_; }
    virtual void execute(ERSimulator& simulator) = 0;
    virtual std::string describe() const = 0;

private:
    int ts_;
};

class ArrivalEvent : public Event {
public:
    ArrivalEvent(int ts, int pid, int esi, Zone zone, int maxWait, int treatment)
        : Event(ts), pid_(pid), esi_(esi), zone_(zone), maxWait_(maxWait), treatment_(treatment) {}
    void execute(ERSimulator& simulator) override;
    std::string describe() const override;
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
    std::string describe() const override;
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
    std::string describe() const override;
    int pid() const { return pid_; }

private:
    int pid_;
};

// The waitlist ordering: highest priority score first, then earliest arrival,
// then smallest patient id.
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
// ERSimulator: all the state of the emergency room.
// ---------------------------------------------------------------------------
class ERSimulator {
public:
    void configure(int resus, int acute, int fast, int nurses, int physicians,
                   int escalationThreshold, int breakInterval, int breakDuration);

    void addEvent(Event* event);
    void run();
    bool runStep();

    int clock() const { return clock_; }
    bool finished() const;
    const std::vector<std::string>& logLines() const { return logLines_; }
    const std::vector<std::string>& stepLines() const { return stepLines_; }
    const std::vector<Patient*>& completed() const { return completed_; }
    const std::vector<std::unique_ptr<Patient>>& patients() const { return patients_; }
    const std::vector<TreatmentBay>& bays() const { return bays_; }
    const std::vector<Clinician>& nurses() const { return nurses_; }
    const std::vector<Clinician>& physicians() const { return physicians_; }
    const PriorityQueue<WaitKey, int>& zoneQueue(Zone zone) const { return zoneQueues_[zone]; }

    // Counters behind the KPI summary.
    int escalatedCount() const { return escalated_; }
    double occupiedMinutes(Zone zone) const { return occupiedMinutes_[zone]; }
    double busyMinutes(ClinicianRole role) const;
    int totalMinutes() const { return clock_; }
    int baysIn(Zone zone) const { return baysInZone_[zone]; }
    int escalationThreshold() const { return escalationThreshold_; }
    int nurseCount() const { return static_cast<int>(nurses_.size()); }
    int physicianCount() const { return static_cast<int>(physicians_.size()); }

    // Requests, called by the events.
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
    void log(const std::string& line);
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
    std::vector<std::unique_ptr<Event>> ownedEvents_;
    std::vector<std::unique_ptr<Patient>> patients_;
    PatientIndex index_;
    std::vector<TreatmentBay> bays_;
    std::vector<Clinician> nurses_;
    std::vector<Clinician> physicians_;
    PriorityQueue<WaitKey, int> zoneQueues_[ZONE_COUNT];
    FifoQueue<int> triageQueue_;
    std::vector<Patient*> completed_;
    std::vector<std::string> logLines_;
    std::vector<std::string> stepLines_;
    int baysInZone_[ZONE_COUNT] = {0, 0, 0};
    double occupiedMinutes_[ZONE_COUNT] = {0, 0, 0};
    double nurseBusyMinutes_ = 0;
    double physicianBusyMinutes_ = 0;
    int escalated_ = 0;
};

// ---------------------------------------------------------------------------
// Configuration and events
// ---------------------------------------------------------------------------
inline void ERSimulator::configure(int resus, int acute, int fast, int nurses, int physicians,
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

inline void ERSimulator::addEvent(Event* event) {
    ownedEvents_.emplace_back(event);
    events_.push(event->ts(), event);
}

inline bool ERSimulator::finished() const {
    if (!events_.empty()) return false;
    for (std::size_t i = 0; i < patients_.size(); ++i) {
        PatientStatus status = patients_[i]->status();
        if (status != DISCHARGED && status != LEFT_LWBS) return false;
    }
    return true;
}

inline void ERSimulator::run() {
    while (runStep()) {
    }
}

inline bool ERSimulator::runStep() {
    if (finished()) return false;
    ++clock_;
    stepLines_.clear();
    processCompletions();
    processEvents();
    processEscalationsAndWalkouts();
    assignResources();
    // Resource use is measured at the end of the minute, once everything is placed.
    for (std::size_t i = 0; i < bays_.size(); ++i) {
        if (bays_[i].status() == BAY_OCCUPIED) occupiedMinutes_[bays_[i].zone()] += 1;
    }
    for (std::size_t i = 0; i < nurses_.size(); ++i) {
        if (nurses_[i].status() == BUSY) nurseBusyMinutes_ += 1;
    }
    for (std::size_t i = 0; i < physicians_.size(); ++i) {
        if (physicians_[i].status() == BUSY) physicianBusyMinutes_ += 1;
    }
    return true;
}

inline void ERSimulator::log(const std::string& line) {
    logLines_.push_back(line);
    stepLines_.push_back(line);
}

// ---------------------------------------------------------------------------
// The pipeline: releases first, then events, then escalation, then assignment
// ---------------------------------------------------------------------------
inline void ERSimulator::processCompletions() {
    // A minute of triage counts towards the patient's service time.
    for (std::size_t i = 0; i < patients_.size(); ++i) {
        if (patients_[i]->status() == IN_TRIAGE) patients_[i]->addTriageService();
    }

    for (std::size_t i = 0; i < nurses_.size(); ++i) {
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
                log(std::to_string(clock_) + " triage done: " + std::to_string(pid));
            }
        }
    }

    for (std::size_t i = 0; i < bays_.size(); ++i) {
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
                log(std::to_string(clock_) + " diagnostics done: " + std::to_string(patient->pid()));
            }
            continue;
        }
        patient->addTreatmentService();
        patient->tickTreatment();
        bay.tick();
        if (patient->treatmentRemaining() <= 0) discharge(*patient);
    }
}

inline void ERSimulator::processEvents() {
    while (!events_.empty() && nextEvent()->ts() == clock_) {
        Event* event = events_.pop();
        event->execute(*this);
    }
}

inline void ERSimulator::processEscalationsAndWalkouts() {
    for (std::size_t i = 0; i < patients_.size(); ++i) {
        Patient& patient = *patients_[i];
        if (patient.status() != WAITING_TRIAGE && patient.status() != WAITING_BAY) continue;
        int waited = clock_ - patient.arrival();
        if (!patient.escalated() && escalationThreshold_ > 0 && waited >= escalationThreshold_) {
            patient.setEscalated();
            ++escalated_;
            log(std::to_string(clock_) + " escalated: " + std::to_string(patient.pid()) +
                " (waiting " + std::to_string(waited) + ")");
        }
        if (patient.esi() >= 3 && waited > patient.maxWait()) walkout(patient);
    }
    rebuildZoneQueues();
}

// The score rises as a patient waits, so the zone heaps are rebuilt every minute.
inline void ERSimulator::rebuildZoneQueues() {
    for (int z = 0; z < ZONE_COUNT; ++z) zoneQueues_[z] = PriorityQueue<WaitKey, int>();
    for (std::size_t i = 0; i < patients_.size(); ++i) {
        Patient& patient = *patients_[i];
        if (patient.status() != WAITING_BAY) continue;
        WaitKey key;
        key.negScore = -patient.priorityScore(clock_, escalationThreshold_);
        key.arrival = patient.arrival();
        key.pid = patient.pid();
        zoneQueues_[patient.zone()].push(key, patient.pid());
    }
}

inline void ERSimulator::assignResources() {
    // Triage line: a free nurse takes the patient who has waited longest.
    while (true) {
        Clinician* nurse = nullptr;
        for (std::size_t i = 0; i < nurses_.size(); ++i) {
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
        log(std::to_string(clock_) + " triage start: " + std::to_string(pid) +
            " nurse " + std::to_string(nurse->id()));
    }

    // Bays, critical zone first.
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
            log(std::to_string(clock_) + " bay " + std::to_string(bay->id()) + " " +
                zoneName(bay->zone()) + ": patient " + std::to_string(pid) +
                " physician " + std::to_string(physician->id()));
        }
    }
}

inline TreatmentBay* ERSimulator::freeBayFor(Zone zone, int esi) {
    for (std::size_t i = 0; i < bays_.size(); ++i) {
        if (bays_[i].zone() == zone && bays_[i].status() == BAY_FREE) return &bays_[i];
    }
    // Overflow rule: an ESI 1 patient may take a free ACUTE bay.
    if (zone == RESUS && esi == 1) {
        for (std::size_t i = 0; i < bays_.size(); ++i) {
            if (bays_[i].zone() == ACUTE && bays_[i].status() == BAY_FREE) return &bays_[i];
        }
    }
    return nullptr;
}

inline Clinician* ERSimulator::freePhysician() {
    for (std::size_t i = 0; i < physicians_.size(); ++i) {
        if (physicians_[i].isAvailable()) return &physicians_[i];
    }
    return nullptr;
}

// ---------------------------------------------------------------------------
// Requests
// ---------------------------------------------------------------------------
inline void ERSimulator::arrive(int pid, int esi, Zone zone, int maxWait, int treatment) {
    std::unique_ptr<Patient> patient(new Patient(pid, esi, zone, maxWait, treatment, clock_));
    index_.insert(pid, patient.get());
    patients_.push_back(std::move(patient));
    Patient* stored = patients_.back().get();
    log(std::to_string(clock_) + " arrival: " + std::to_string(pid) + " ESI " +
        std::to_string(esi) + " " + zoneName(zone));
    if (esi == 1) {
        stored->setStatus(WAITING_BAY);   // ESI 1 bypasses triage
    } else {
        stored->setStatus(WAITING_TRIAGE);
        triageQueue_.push(pid);
    }
}

inline void ERSimulator::startDiagnostics(int pid, int duration) {
    Patient* patient = index_.find(pid);
    if (patient == nullptr || patient->status() != IN_TREATMENT) {
        log(std::to_string(clock_) + " diagnostics ignored: " + std::to_string(pid));
        return;
    }
    patient->setStatus(IN_DIAGNOSTICS);
    patient->setDiagnosticsRemaining(duration);
    log(std::to_string(clock_) + " diagnostics start: " + std::to_string(pid) + " for " +
        std::to_string(duration));
}

inline void ERSimulator::leave(int pid) {
    Patient* patient = index_.find(pid);
    if (patient == nullptr || (patient->status() != WAITING_TRIAGE &&
                               patient->status() != WAITING_BAY)) {
        log(std::to_string(clock_) + " leave ignored: " + std::to_string(pid));
        return;
    }
    if (patient->esi() <= 2) {
        log(std::to_string(clock_) + " leave refused, ESI " + std::to_string(patient->esi()) +
            ": " + std::to_string(pid));
        return;
    }
    walkout(*patient);
}

inline void ERSimulator::discharge(Patient& patient) {
    patient.setDeparture(clock_);
    patient.setStatus(DISCHARGED);
    completed_.push_back(&patient);
    for (std::size_t i = 0; i < bays_.size(); ++i) {
        if (bays_[i].patientId() == patient.pid()) bays_[i].startCleaning();
    }
    for (std::size_t i = 0; i < physicians_.size(); ++i) {
        if (physicians_[i].patientId() == patient.pid()) finishClinician(physicians_[i]);
    }
    log(std::to_string(clock_) + " discharged: " + std::to_string(patient.pid()));
}

inline void ERSimulator::walkout(Patient& patient) {
    patient.setDeparture(clock_);
    patient.setStatus(LEFT_LWBS);
    completed_.push_back(&patient);
    log(std::to_string(clock_) + " left without being seen: " + std::to_string(patient.pid()));
}

inline void ERSimulator::finishClinician(Clinician& clinician) {
    clinician.release();
    if (breakInterval_ > 0) {
        // The handled counter is advanced by tick(); here only the release matters.
    }
}

inline double ERSimulator::busyMinutes(ClinicianRole role) const {
    return role == TRIAGE_NURSE ? nurseBusyMinutes_ : physicianBusyMinutes_;
}

inline int ERSimulator::waitingCount() const {
    int count = 0;
    for (std::size_t i = 0; i < patients_.size(); ++i) {
        PatientStatus status = patients_[i]->status();
        if (status == WAITING_TRIAGE || status == WAITING_BAY) ++count;
    }
    return count;
}

inline int ERSimulator::activeCount() const {
    int count = 0;
    for (std::size_t i = 0; i < patients_.size(); ++i) {
        PatientStatus status = patients_[i]->status();
        if (status == IN_TRIAGE || status == IN_TREATMENT || status == IN_DIAGNOSTICS) ++count;
    }
    return count;
}

// ---------------------------------------------------------------------------
// Event bodies
// ---------------------------------------------------------------------------
inline void ArrivalEvent::execute(ERSimulator& simulator) {
    simulator.arrive(pid_, esi_, zone_, maxWait_, treatment_);
}

inline std::string ArrivalEvent::describe() const {
    return "A " + std::to_string(pid_) + " ESI " + std::to_string(esi_) + " " + zoneName(zone_);
}

inline void DiagnosticEvent::execute(ERSimulator& simulator) {
    simulator.startDiagnostics(pid_, duration_);
}

inline std::string DiagnosticEvent::describe() const {
    return "D " + std::to_string(pid_) + " for " + std::to_string(duration_);
}

inline void LeaveEvent::execute(ERSimulator& simulator) { simulator.leave(pid_); }

inline std::string LeaveEvent::describe() const { return "L " + std::to_string(pid_); }

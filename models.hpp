// models.hpp
//
// The entities of the emergency room: Patient, TreatmentBay, Clinician, plus
// the small enums that name their states.

#pragma once

#include <string>

// --- Constants the project description leaves open -------------------------
// A triage assessment takes 2 timesteps (stated in the description).
const int TRIAGE_DURATION = 2;
// A bay needs a short turnaround before it can take the next patient.
const int CLEANING_DURATION = 1;
// Alpha in the priority score: urgency points added per escalation step.
const int ESCALATION_ALPHA = 10;

enum Zone { RESUS = 0, ACUTE = 1, FAST = 2, ZONE_COUNT = 3 };

enum PatientStatus {
    WAITING_TRIAGE,
    IN_TRIAGE,
    WAITING_BAY,
    IN_TREATMENT,
    IN_DIAGNOSTICS,
    DISCHARGED,
    LEFT_LWBS
};

enum BayStatus { BAY_FREE, BAY_OCCUPIED, BAY_CLEANING };

enum ClinicianRole { TRIAGE_NURSE, PHYSICIAN };

enum ClinicianStatus { AVAILABLE, BUSY, ON_BREAK };

inline std::string zoneName(Zone zone) {
    if (zone == RESUS) return "RESUS";
    if (zone == ACUTE) return "ACUTE";
    return "FAST";
}

inline Zone zoneFromName(const std::string& name) {
    if (name == "RESUS") return RESUS;
    if (name == "FAST") return FAST;
    return ACUTE;
}

inline std::string statusName(PatientStatus status) {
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

// ---------------------------------------------------------------------------
// Patient: attributes, the timestamps AT/TT/BT/DT, and its live state.
// ---------------------------------------------------------------------------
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

    // Remaining timesteps in each stage.
    int triageRemaining() const { return triageRemaining_; }
    void setTriageRemaining(int value) { triageRemaining_ = value; }
    void tickTriage() { --triageRemaining_; }

    int diagnosticsRemaining() const { return diagnosticsRemaining_; }
    void setDiagnosticsRemaining(int value) { diagnosticsRemaining_ = value; }
    void tickDiagnostics() { --diagnosticsRemaining_; }

    int treatmentRemaining() const { return treatmentRemaining_; }
    void setTreatmentRemaining(int value) { treatmentRemaining_ = value; }
    void tickTreatment() { --treatmentRemaining_; }

    // Service time pieces, so ST = triage + diagnostics + treatment.
    void addTriageService() { ++serviceTriage_; }
    void addDiagnosticsService() { ++serviceDiagnostics_; }
    void addTreatmentService() { ++serviceTreatment_; }
    int serviceTime() const { return serviceTriage_ + serviceDiagnostics_ + serviceTreatment_; }

    // Dynamic priority: (6 - ESI) * 100 + alpha * floor(wait / threshold).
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

// ---------------------------------------------------------------------------
// TreatmentBay: one physical bay in one zone.
// ---------------------------------------------------------------------------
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

// ---------------------------------------------------------------------------
// Clinician: a triage nurse or a physician, with the fatigue counter.
// ---------------------------------------------------------------------------
class Clinician {
public:
    Clinician() : id_(0), role_(TRIAGE_NURSE), status_(AVAILABLE), busyRemaining_(0),
                  handled_(0), breakRemaining_(0), busyTotal_(0), patientId_(-1) {}

    Clinician(int id, ClinicianRole role)
        : id_(id), role_(role), status_(AVAILABLE), busyRemaining_(0),
          handled_(0), breakRemaining_(0), busyTotal_(0), patientId_(-1) {}

    int id() const { return id_; }
    ClinicianRole role() const { return role_; }
    ClinicianStatus status() const { return status_; }
    int busyRemaining() const { return busyRemaining_; }
    int handled() const { return handled_; }
    int busyTotal() const { return busyTotal_; }

    int patientId() const { return patientId_; }

    bool isAvailable() const { return status_ == AVAILABLE; }

    void startWork(int pid, int duration) {
        status_ = BUSY;
        busyRemaining_ = duration;
        patientId_ = pid;
        ++busyTotal_;
    }

    void release() {
        status_ = AVAILABLE;
        busyRemaining_ = 0;
        patientId_ = -1;
    }

    // Returns true when the shift of work is finished.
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
    int busyTotal_;
    int patientId_;
};

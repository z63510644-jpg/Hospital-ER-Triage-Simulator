// ER triage simulator - Data Structures project
// build: g++ -std=c++17 -O2 -o er_sim main.cpp

#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>

using namespace std;

enum { RESUS, ACUTE, FAST, ZONES };
enum { WAIT_TRIAGE, IN_TRIAGE, WAIT_BAY, IN_TREAT, IN_DIAG, DISCHARGED, LWBS };
enum { BAY_FREE, BAY_BUSY, BAY_CLEAN };
enum { NURSE, DOCTOR };
enum { FREE, BUSY, ON_BREAK };

const int TRIAGE_TIME = 2;
const int CLEAN_TIME = 1;
const int ALPHA = 10;

struct Patient {
    int pid, esi, zone;
    int maxWait, treatLen, arrival;
    int bayTime, departure;
    int status;
    int diagLeft, treatLeft;
    int triageMins, diagMins, treatMins;
    int triageStart;
    bool escalated;
    Patient(int newPid, int newEsi, int newZone, int newMaxWait, int newTreat, int now) {
        pid = newPid;
        esi = newEsi;
        zone = newZone;
        maxWait = newMaxWait;
        treatLen = newTreat;
        arrival = now;
        bayTime = -1;
        departure = -1;
        status = WAIT_TRIAGE;
        diagLeft = 0;
        treatLeft = newTreat;
        triageMins = 0;
        diagMins = 0;
        treatMins = 0;
        triageStart = -1;
        escalated = false;
    }
};

struct Bay {
    int id, zone, status, patientId, remaining;
    Bay() {
        id = 0;
        zone = ACUTE;
        status = BAY_FREE;
        patientId = -1;
        remaining = 0;
    }
    Bay(int newId, int newZone) {
        id = newId;
        zone = newZone;
        status = BAY_FREE;
        patientId = -1;
        remaining = 0;
    }
};

struct Clinician {
    int id, role, status, busyLeft, handled, breakLeft, patientId;
    Clinician() {
        id = 0;
        role = NURSE;
        status = FREE;
        busyLeft = 0;
        handled = 0;
        breakLeft = 0;
        patientId = -1;
    }
    Clinician(int newId, int newRole) {
        id = newId;
        role = newRole;
        status = FREE;
        busyLeft = 0;
        handled = 0;
        breakLeft = 0;
        patientId = -1;
    }
};

struct Event {
    char type;
    int ts, pid, esi, maxWait, treatment, duration, zone;
};

struct WaitKey {
    int negScore, arrival, pid;
    bool operator<(const WaitKey& other) const {
        if (negScore != other.negScore) return negScore < other.negScore;
        if (arrival != other.arrival) return arrival < other.arrival;
        return pid < other.pid;
    }
};

string zoneName(int zone) {
    if (zone == RESUS) return "RESUS";
    if (zone == ACUTE) return "ACUTE";
    return "FAST";
}

int zoneFromName(const string& name) {
    if (name == "RESUS") return RESUS;
    if (name == "FAST") return FAST;
    return ACUTE;
}

string statusName(int status) {
    if (status == WAIT_TRIAGE) return "Waiting_Triage";
    if (status == IN_TRIAGE) return "In_Triage";
    if (status == WAIT_BAY) return "Waiting_Bay";
    if (status == IN_TREAT) return "In_Treatment";
    if (status == IN_DIAG) return "In_Diagnostics";
    if (status == DISCHARGED) return "Discharged";
    return "Left_LWBS";
}

int score(Patient* p, int now, int escThreshold) {
    int steps = escThreshold > 0 ? (now - p->arrival) / escThreshold : 0;
    return (6 - p->esi) * 100 + ALPHA * steps;
}

int waitingTime(Patient* p) {
    if (p->status == LWBS) return p->departure - p->arrival;
    return p->bayTime - p->arrival;
}

int serviceTime(Patient* p) {
    return p->triageMins + p->diagMins + p->treatMins;
}

bool tickClinician(Clinician& c, int breakEvery, int breakLen) {
    if (c.status == ON_BREAK) {
        c.breakLeft--;
        if (c.breakLeft <= 0) {
            c.status = FREE;
            c.breakLeft = 0;
        }
        return false;
    }
    if (c.status != BUSY) return false;
    c.busyLeft--;
    if (c.busyLeft > 0) return false;
    c.status = FREE;
    c.patientId = -1;
    c.handled++;
    if (breakEvery > 0 && c.handled >= breakEvery) {
        c.handled = 0;
        c.status = ON_BREAK;
        c.breakLeft = breakLen;
    }
    return true;
}

string oneDecimal(double value);
string trim(const string& text);

class PatientIndex {
public:
    PatientIndex() {
        for (int i = 0; i < BUCKETS; i++) buckets[i] = 0;
    }
    ~PatientIndex() {
        for (int i = 0; i < BUCKETS; i++) {
            Node* p = buckets[i];
            while (p != 0) {
                Node* next = p->next;
                delete p;
                p = next;
            }
        }
    }
    void insert(int pid, Patient* patient) {
        int b = bucketFor(pid);
        Node* p = buckets[b];
        while (p != 0) {
            if (p->pid == pid) {
                p->patient = patient;
                return;
            }
            p = p->next;
        }
        Node* node = new Node;
        node->pid = pid;
        node->patient = patient;
        node->next = buckets[b];
        buckets[b] = node;
    }
    Patient* find(int pid) {
        Node* p = buckets[bucketFor(pid)];
        while (p != 0) {
            if (p->pid == pid) return p->patient;
            p = p->next;
        }
        return 0;
    }

private:
    static const int BUCKETS = 64;
    struct Node {
        int pid;
        Patient* patient;
        Node* next;
    };
    Node* buckets[BUCKETS];
    int bucketFor(int pid) {
        int key = pid < 0 ? -pid : pid;
        return key % BUCKETS;
    }
};

class FifoQueue {
public:
    FifoQueue() {
        slots = new int[8];
        cap = 8;
        head = 0;
        count = 0;
    }
    ~FifoQueue() { delete[] slots; }
    void push(int pid) {
        if (count == cap) grow();
        slots[(head + count) % cap] = pid;
        count++;
    }
    int pop() {
        int pid = slots[head];
        head = (head + 1) % cap;
        count--;
        return pid;
    }
    bool empty() { return count == 0; }

private:
    int* slots;
    int cap, head, count;
    void grow() {
        int* bigger = new int[cap * 2];
        for (int i = 0; i < count; i++) bigger[i] = slots[(head + i) % cap];
        delete[] slots;
        slots = bigger;
        cap = cap * 2;
        head = 0;
    }
};

class EventQueue {
public:
    EventQueue() {
        items = new Event[8];
        cap = 8;
        head = 0;
        end = 0;
    }
    ~EventQueue() { delete[] items; }
    bool empty() { return head == end; }
    Event first() { return items[head]; }
    void push(Event e) {
        if (end == cap) makeRoom();
        int i = end;
        while (i > head && items[i - 1].ts > e.ts) {
            items[i] = items[i - 1];
            i--;
        }
        items[i] = e;
        end++;
    }
    Event pop() {
        Event e = items[head];
        head++;
        if (head == end) {
            head = 0;
            end = 0;
        }
        return e;
    }

private:
    Event* items;
    int cap, head, end;
    void makeRoom() {
        if (head > 0) {
            for (int i = head; i < end; i++) items[i - head] = items[i];
            end = end - head;
            head = 0;
        }
        if (end == cap) {
            Event* bigger = new Event[cap * 2];
            for (int i = 0; i < end; i++) bigger[i] = items[i];
            delete[] items;
            items = bigger;
            cap = cap * 2;
        }
    }
};

class WaitQueue {
public:
    WaitQueue() {
        keys = new WaitKey[8];
        pids = new int[8];
        cap = 8;
        head = 0;
        end = 0;
    }
    ~WaitQueue() {
        delete[] keys;
        delete[] pids;
    }
    bool empty() { return head == end; }
    int size() { return end - head; }
    int pidAt(int i) { return pids[head + i]; }
    void clear() {
        head = 0;
        end = 0;
    }
    void push(WaitKey key, int pid) {
        if (end == cap) makeRoom();
        int i = end;
        while (i > head && key < keys[i - 1]) {
            keys[i] = keys[i - 1];
            pids[i] = pids[i - 1];
            i--;
        }
        keys[i] = key;
        pids[i] = pid;
        end++;
    }
    int pop() {
        int pid = pids[head];
        head++;
        if (head == end) {
            head = 0;
            end = 0;
        }
        return pid;
    }

private:
    WaitKey* keys;
    int* pids;
    int cap, head, end;
    void makeRoom() {
        if (head > 0) {
            for (int i = head; i < end; i++) {
                keys[i - head] = keys[i];
                pids[i - head] = pids[i];
            }
            end = end - head;
            head = 0;
        }
        if (end == cap) {
            WaitKey* newKeys = new WaitKey[cap * 2];
            int* newPids = new int[cap * 2];
            for (int i = 0; i < end; i++) {
                newKeys[i] = keys[i];
                newPids[i] = pids[i];
            }
            delete[] keys;
            delete[] pids;
            keys = newKeys;
            pids = newPids;
            cap = cap * 2;
        }
    }
};

class ERSimulator {
public:
    ERSimulator() {
        clock = 0;
        escThreshold = 15;
        breakEvery = 5;
        breakLen = 3;
        patients = 0;
        patientCount = 0;
        patientCap = 0;
        completed = 0;
        completedCount = 0;
        completedCap = 0;
        stepLines = 0;
        stepCount = 0;
        stepCap = 0;
        bays = 0;
        bayCount = 0;
        nurses = 0;
        nurseCount = 0;
        doctors = 0;
        doctorCount = 0;
        for (int i = 0; i < ZONES; i++) {
            baysInZone[i] = 0;
            occupiedMinutes[i] = 0;
        }
        nurseBusy = 0;
        doctorBusy = 0;
        escalated = 0;
    }

    ~ERSimulator() {
        for (int i = 0; i < patientCount; i++) delete patients[i];
        delete[] patients;
        delete[] completed;
        delete[] stepLines;
        delete[] bays;
        delete[] nurses;
        delete[] doctors;
    }

    void configure(int resus, int acute, int fast, int nurseN, int docN,
                   int threshold, int every, int length) {
        escThreshold = threshold;
        breakEvery = every;
        breakLen = length;
        baysInZone[RESUS] = resus;
        baysInZone[ACUTE] = acute;
        baysInZone[FAST] = fast;
        bayCount = resus + acute + fast;
        bays = new Bay[bayCount];
        int id = 1;
        for (int i = 0; i < resus; i++) bays[i] = Bay(id++, RESUS);
        for (int i = 0; i < acute; i++) bays[i + resus] = Bay(id++, ACUTE);
        for (int i = 0; i < fast; i++) bays[i + resus + acute] = Bay(id++, FAST);
        nurseCount = nurseN;
        nurses = new Clinician[nurseN];
        for (int i = 0; i < nurseN; i++) nurses[i] = Clinician(i + 1, NURSE);
        doctorCount = docN;
        doctors = new Clinician[docN];
        for (int i = 0; i < docN; i++) doctors[i] = Clinician(i + 1, DOCTOR);
    }

    void addEvent(Event e) { events.push(e); }

    void run() {
        while (step()) {
        }
    }

    bool finished() {
        if (!events.empty()) return false;
        for (int i = 0; i < patientCount; i++) {
            int s = patients[i]->status;
            if (s != DISCHARGED && s != LWBS) return false;
        }
        return true;
    }

    bool step() {
        if (finished()) return false;
        clock++;
        stepCount = 0;
        doCompletions();
        doEvents();
        doEscalations();
        assign();
        for (int i = 0; i < bayCount; i++) {
            if (bays[i].status == BAY_BUSY) occupiedMinutes[bays[i].zone] += 1;
        }
        for (int i = 0; i < nurseCount; i++) {
            if (nurses[i].status == BUSY) nurseBusy += 1;
        }
        for (int i = 0; i < doctorCount; i++) {
            if (doctors[i].status == BUSY) doctorBusy += 1;
        }
        return true;
    }

    Patient* patient(int pid) { return index.find(pid); }

    void arrive(int pid, int esi, int zone, int maxWait, int treatment) {
        Patient* p = new Patient(pid, esi, zone, maxWait, treatment, clock);
        index.insert(pid, p);
        addPatient(p);
        log(to_string(clock) + " arrival: " + to_string(pid) + " ESI " + to_string(esi) + " " + zoneName(zone));
        if (esi == 1) {
            p->status = WAIT_BAY;
        } else {
            p->status = WAIT_TRIAGE;
            triageQueue.push(pid);
        }
    }

    void startDiag(int pid, int duration) {
        Patient* p = index.find(pid);
        if (p == 0 || p->status != IN_TREAT) {
            log(to_string(clock) + " diagnostics ignored: " + to_string(pid));
            return;
        }
        p->status = IN_DIAG;
        p->diagLeft = duration;
        log(to_string(clock) + " diagnostics start: " + to_string(pid) + " for " + to_string(duration));
    }

    void leave(int pid) {
        Patient* p = index.find(pid);
        if (p == 0 || (p->status != WAIT_TRIAGE && p->status != WAIT_BAY)) {
            log(to_string(clock) + " leave ignored: " + to_string(pid));
            return;
        }
        if (p->esi <= 2) {
            log(to_string(clock) + " leave refused, ESI " + to_string(p->esi) + ": " + to_string(pid));
            return;
        }
        walkout(*p);
    }

    void doCompletions() {
        for (int i = 0; i < patientCount; i++) {
            if (patients[i]->status == IN_TRIAGE) patients[i]->triageMins++;
        }
        for (int i = 0; i < nurseCount; i++) {
            int pid = nurses[i].patientId;
            if (!tickClinician(nurses[i], breakEvery, breakLen)) continue;
            Patient* p = index.find(pid);
            if (p != 0 && p->status == IN_TRIAGE) {
                p->status = WAIT_BAY;
                log(to_string(clock) + " triage done: " + to_string(pid));
            }
        }
        for (int i = 0; i < bayCount; i++) {
            Bay& bay = bays[i];
            if (bay.status == BAY_CLEAN) {
                bay.remaining--;
                if (bay.remaining <= 0) {
                    bay.status = BAY_FREE;
                    bay.patientId = -1;
                    bay.remaining = 0;
                }
                continue;
            }
            if (bay.status != BAY_BUSY) continue;
            Patient* p = index.find(bay.patientId);
            if (p == 0) {
                bay.status = BAY_FREE;
                bay.patientId = -1;
                bay.remaining = 0;
                continue;
            }
            if (p->status == IN_DIAG) {
                p->diagMins++;
                p->diagLeft--;
                if (p->diagLeft <= 0) {
                    p->status = IN_TREAT;
                    log(to_string(clock) + " diagnostics done: " + to_string(p->pid));
                }
                continue;
            }
            p->treatMins++;
            bay.remaining--;
            p->treatLeft--;
            if (p->treatLeft <= 0) discharge(*p);
        }
    }

    void doEvents() {
        while (!events.empty() && events.first().ts == clock) {
            Event e = events.pop();
            if (e.type == 'A') arrive(e.pid, e.esi, e.zone, e.maxWait, e.treatment);
            else if (e.type == 'D') startDiag(e.pid, e.duration);
            else leave(e.pid);
        }
    }

    void doEscalations() {
        for (int i = 0; i < patientCount; i++) {
            Patient& p = *patients[i];
            if (p.status != WAIT_TRIAGE && p.status != WAIT_BAY) continue;
            int waited = clock - p.arrival;
            if (!p.escalated && escThreshold > 0 && waited >= escThreshold) {
                p.escalated = true;
                escalated++;
                log(to_string(clock) + " escalated: " + to_string(p.pid) +
                    " (waiting " + to_string(waited) + ")");
            }
            if (p.esi >= 3 && waited > p.maxWait) walkout(p);
        }
        rebuildQueues();
    }

    void rebuildQueues() {
        for (int z = 0; z < ZONES; z++) zoneQueues[z].clear();
        for (int i = 0; i < patientCount; i++) {
            Patient& p = *patients[i];
            if (p.status != WAIT_BAY) continue;
            WaitKey key;
            key.negScore = -score(&p, clock, escThreshold);
            key.arrival = p.arrival;
            key.pid = p.pid;
            zoneQueues[p.zone].push(key, p.pid);
        }
    }

    void assign() {
        while (!triageQueue.empty()) {
            Clinician* nurse = 0;
            for (int i = 0; i < nurseCount; i++) {
                if (nurses[i].status == FREE) {
                    nurse = &nurses[i];
                    break;
                }
            }
            if (nurse == 0) break;
            int pid = triageQueue.pop();
            Patient* p = index.find(pid);
            if (p == 0 || p->status != WAIT_TRIAGE) continue;
            p->status = IN_TRIAGE;
            p->triageStart = clock;
            nurse->status = BUSY;
            nurse->busyLeft = TRIAGE_TIME;
            nurse->patientId = pid;
            log(to_string(clock) + " triage start: " + to_string(pid) + " nurse " + to_string(nurse->id));
        }
        for (int z = 0; z < ZONES; z++) {
            while (!zoneQueues[z].empty()) {
                int pid = zoneQueues[z].pidAt(0);
                Patient* p = index.find(pid);
                if (p == 0 || p->status != WAIT_BAY) {
                    zoneQueues[z].pop();
                    continue;
                }
                Bay* bay = freeBayFor(z, p->esi);
                Clinician* doc = freeDoc();
                if (bay == 0 || doc == 0) break;
                zoneQueues[z].pop();
                p->status = IN_TREAT;
                p->bayTime = clock;
                p->treatLeft = p->treatLen;
                bay->status = BAY_BUSY;
                bay->patientId = pid;
                bay->remaining = p->treatLen;
                doc->status = BUSY;
                doc->busyLeft = p->treatLen;
                doc->patientId = pid;
                log(to_string(clock) + " bay " + to_string(bay->id) + " " + zoneName(bay->zone) +
                    ": patient " + to_string(pid) + " physician " + to_string(doc->id));
            }
        }
    }

    Bay* freeBayFor(int zone, int esi) {
        for (int i = 0; i < bayCount; i++) {
            if (bays[i].zone == zone && bays[i].status == BAY_FREE) return &bays[i];
        }
        if (zone == RESUS && esi == 1) {
            for (int i = 0; i < bayCount; i++) {
                if (bays[i].zone == ACUTE && bays[i].status == BAY_FREE) return &bays[i];
            }
        }
        return 0;
    }

    Clinician* freeDoc() {
        for (int i = 0; i < doctorCount; i++) {
            if (doctors[i].status == FREE) return &doctors[i];
        }
        return 0;
    }

    void discharge(Patient& p) {
        p.departure = clock;
        p.status = DISCHARGED;
        addCompleted(&p);
        for (int i = 0; i < bayCount; i++) {
            if (bays[i].patientId == p.pid) {
                bays[i].status = BAY_CLEAN;
                bays[i].patientId = -1;
                bays[i].remaining = CLEAN_TIME;
            }
        }
        for (int i = 0; i < doctorCount; i++) {
            if (doctors[i].patientId == p.pid) {
                doctors[i].status = FREE;
                doctors[i].busyLeft = 0;
                doctors[i].patientId = -1;
            }
        }
        log(to_string(clock) + " discharged: " + to_string(p.pid));
    }

    void walkout(Patient& p) {
        p.departure = clock;
        p.status = LWBS;
        addCompleted(&p);
        log(to_string(clock) + " left without being seen: " + to_string(p.pid));
    }

    void log(const string& line) { addStep(line); }

    int waitingCount() {
        int n = 0;
        for (int i = 0; i < patientCount; i++) {
            int s = patients[i]->status;
            if (s == WAIT_TRIAGE || s == WAIT_BAY) n++;
        }
        return n;
    }

    int activeCount() {
        int n = 0;
        for (int i = 0; i < patientCount; i++) {
            int s = patients[i]->status;
            if (s == IN_TRIAGE || s == IN_TREAT || s == IN_DIAG) n++;
        }
        return n;
    }

    double busyMinutes(int role) {
        return role == NURSE ? nurseBusy : doctorBusy;
    }

    int bayCountIn(int zone) { return baysInZone[zone]; }
    double occupied(int zone) { return occupiedMinutes[zone]; }
    int nurseTotal() { return nurseCount; }
    int doctorTotal() { return doctorCount; }
    int completedTotal() { return completedCount; }
    Patient* completedAt(int i) { return completed[i]; }
    int lineCount() { return stepCount; }
    string lineAt(int i) { return stepLines[i]; }

    int clock;
    int escThreshold;
    int breakEvery;
    int breakLen;
    EventQueue events;
    PatientIndex index;
    FifoQueue triageQueue;
    WaitQueue zoneQueues[ZONES];
    int escalated;

private:
    Patient** patients;
    int patientCount, patientCap;
    Patient** completed;
    int completedCount, completedCap;
    string* stepLines;
    int stepCount, stepCap;
    Bay* bays;
    int bayCount;
    Clinician* nurses;
    int nurseCount;
    Clinician* doctors;
    int doctorCount;
    int baysInZone[ZONES];
    double occupiedMinutes[ZONES];
    double nurseBusy, doctorBusy;

    void addPatient(Patient* p) {
        if (patientCount == patientCap) {
            patientCap = patientCap == 0 ? 16 : patientCap * 2;
            Patient** bigger = new Patient*[patientCap];
            for (int i = 0; i < patientCount; i++) bigger[i] = patients[i];
            delete[] patients;
            patients = bigger;
        }
        patients[patientCount++] = p;
    }

    void addCompleted(Patient* p) {
        if (completedCount == completedCap) {
            completedCap = completedCap == 0 ? 16 : completedCap * 2;
            Patient** bigger = new Patient*[completedCap];
            for (int i = 0; i < completedCount; i++) bigger[i] = completed[i];
            delete[] completed;
            completed = bigger;
        }
        completed[completedCount++] = p;
    }

    void addStep(const string& line) {
        if (stepCount == stepCap) {
            stepCap = stepCap == 0 ? 16 : stepCap * 2;
            string* bigger = new string[stepCap];
            for (int i = 0; i < stepCount; i++) bigger[i] = stepLines[i];
            delete[] stepLines;
            stepLines = bigger;
        }
        stepLines[stepCount++] = line;
    }

public:
    void runInteractive() {
        while (step()) {
            show();
            cout << "Press Enter for the next minute, or q to stop: " << flush;
            string answer;
            if (!getline(cin, answer)) {
                cout << "\n";
                return;
            }
            if (trim(answer) == "q" || trim(answer) == "Q") {
                cout << "Stopped early. The output file holds everything that ran.\n";
                return;
            }
        }
    }

    void show() {
        cout << "\n===== MINUTE " << clock << " =====\n";
        cout << "Active patients: " << activeCount() << ", waiting: " << waitingCount() << "\n";
        cout << "Bays:\n";
        for (int z = 0; z < ZONES; z++) {
            cout << "  " << zoneName(z) << ":";
            bool any = false;
            for (int i = 0; i < bayCount; i++) {
                Bay& bay = bays[i];
                if (bay.zone != z) continue;
                any = true;
                cout << "  bay " << bay.id << " ";
                if (bay.status == BAY_FREE) cout << "Free";
                else if (bay.status == BAY_CLEAN) cout << "Cleaning(" << bay.remaining << ")";
                else cout << "P" << bay.patientId << "(" << bay.remaining << ")";
            }
            cout << (any ? "\n" : "  none\n");
        }
        cout << "Waiting queues:\n";
        for (int z = 0; z < ZONES; z++) {
            cout << "  " << zoneName(z) << ":";
            if (zoneQueues[z].empty()) cout << "  empty";
            for (int i = 0; i < zoneQueues[z].size() && i < 3; i++) {
                Patient* p = index.find(zoneQueues[z].pidAt(i));
                if (p != 0) cout << "  " << p->pid << " score " << score(p, clock, escThreshold);
            }
            cout << "\n";
        }
        cout << "Clinicians:\n";
        showClinicians("  nurses", nurses, nurseCount);
        showClinicians("  physicians", doctors, doctorCount);
        cout << "This minute:\n";
        if (stepCount == 0) cout << "  nothing\n";
        for (int i = 0; i < stepCount; i++) cout << "  " << stepLines[i] << "\n";
    }

    void showClinicians(const string& label, Clinician* list, int n) {
        cout << label << ":";
        for (int i = 0; i < n; i++) {
            cout << "  " << list[i].id << " ";
            if (list[i].status == FREE) cout << "Available";
            else if (list[i].status == ON_BREAK) cout << "On_Break";
            else cout << "Busy(P" << list[i].patientId << ")";
        }
        cout << "\n";
    }
};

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

string takeLine(string* lines, int n, int& position) {
    if (position >= n) throw runtime_error("the input file ended early");
    return lines[position++];
}

void readInput(const string& path, ERSimulator& sim) {
    ifstream file(path.c_str());
    if (!file) throw runtime_error("cannot open the file");
    int room = 64;
    string* lines = new string[room];
    int n = 0;
    string raw;
    while (getline(file, raw)) {
        size_t comment = raw.find('#');
        if (comment != string::npos) raw = raw.substr(0, comment);
        string line = trim(raw);
        if (line.empty()) continue;
        if (n == room) {
            room = room * 2;
            string* bigger = new string[room];
            for (int i = 0; i < n; i++) bigger[i] = lines[i];
            delete[] lines;
            lines = bigger;
        }
        lines[n++] = line;
    }
    int position = 0;
    int resus, acute, fast, nurseN, docN;
    istringstream capacity(takeLine(lines, n, position));
    capacity >> resus >> acute >> fast >> nurseN >> docN;
    int threshold, every, length;
    istringstream parameters(takeLine(lines, n, position));
    parameters >> threshold >> every >> length;
    sim.configure(resus, acute, fast, nurseN, docN, threshold, every, length);
    if (docN <= 0) throw runtime_error("the configuration needs at least one physician");
    istringstream countLine(takeLine(lines, n, position));
    int eventCount = 0;
    countLine >> eventCount;
    if (!countLine) throw runtime_error("the event count line is not a number");
    for (int i = 0; i < eventCount; i++) {
        istringstream parts(takeLine(lines, n, position));
        string code;
        parts >> code;
        Event e;
        e.esi = 0;
        e.maxWait = 0;
        e.treatment = 0;
        e.duration = 0;
        e.zone = ACUTE;
        if (code == "A") {
            string zone;
            parts >> e.ts >> e.pid >> e.esi >> zone >> e.maxWait >> e.treatment;
            if (e.ts < 1) throw runtime_error("event at timestep 0: timesteps start at 1");
            e.type = 'A';
            e.zone = zoneFromName(zone);
            int available = e.zone == RESUS ? resus : e.zone == ACUTE ? acute : fast;
            if (available <= 0) {
                throw runtime_error("patient " + to_string(e.pid) + " needs a " + zone +
                                    " bay but the configuration has none");
            }
        } else if (code == "D") {
            parts >> e.ts >> e.pid >> e.duration;
            if (e.ts < 1) throw runtime_error("event at timestep 0: timesteps start at 1");
            e.type = 'D';
        } else if (code == "L") {
            parts >> e.ts >> e.pid;
            if (e.ts < 1) throw runtime_error("event at timestep 0: timesteps start at 1");
            e.type = 'L';
        } else {
            throw runtime_error("unknown event code: " + code);
        }
        sim.addEvent(e);
    }
    delete[] lines;
}

string recordsText(ERSimulator& sim) {
    int n = sim.completedTotal();
    Patient** list = new Patient*[n + 1];
    for (int i = 0; i < n; i++) list[i] = sim.completedAt(i);
    for (int i = 0; i < n - 1; i++) {
        int best = i;
        for (int j = i + 1; j < n; j++) {
            if (list[j]->departure < list[best]->departure ||
                (list[j]->departure == list[best]->departure && list[j]->pid < list[best]->pid)) {
                best = j;
            }
        }
        if (best != i) {
            Patient* held = list[i];
            list[i] = list[best];
            list[best] = held;
        }
    }
    string text;
    for (int i = 0; i < n; i++) {
        Patient* p = list[i];
        text += to_string(p->departure) + " " + to_string(p->pid) + " " + to_string(p->esi) + " " +
                to_string(p->arrival) + " " + to_string(waitingTime(p)) + " " + to_string(serviceTime(p)) + " " +
                statusName(p->status) + "\n";
    }
    delete[] list;
    return text;
}

string summaryText(ERSimulator& sim) {
    int total = sim.completedTotal();
    int discharged = 0, lwbs = 0;
    int perEsi[6] = {0};
    double waitSum[6] = {0, 0, 0, 0, 0, 0};
    double waitTotal = 0, serviceTotal = 0;
    for (int i = 0; i < total; i++) {
        Patient* p = sim.completedAt(i);
        if (p->status == DISCHARGED) discharged++;
        else lwbs++;
        perEsi[p->esi]++;
        waitSum[p->esi] += waitingTime(p);
        waitTotal += waitingTime(p);
        serviceTotal += serviceTime(p);
    }
    double minutes = sim.clock > 0 ? sim.clock : 1;
    string counts, perLevel;
    for (int e = 1; e <= 5; e++) {
        counts += (e > 1 ? string(", ") : string("")) + "ESI " + to_string(e) + ": " + to_string(perEsi[e]);
        perLevel += (e > 1 ? string(", ") : string("")) + to_string(e) + ": " +
                    (perEsi[e] ? oneDecimal(waitSum[e] / perEsi[e]) : "-");
    }
    string text = "=== SUMMARY ===\n";
    text += "Patients: " + to_string(total) + "  (" + counts + ")\n";
    text += "Discharged: " + to_string(discharged) + ", Left_LWBS: " + to_string(lwbs) + "\n";
    text += "Waiting time: average " + oneDecimal(total ? waitTotal / total : 0) + ", by ESI " + perLevel + "\n";
    text += "Service time: average " + oneDecimal(total ? serviceTotal / total : 0) + "\n";
    string zones;
    double occupied = 0;
    int bays = 0;
    for (int z = 0; z < ZONES; z++) {
        double percent = sim.bayCountIn(z) ? sim.occupied(z) / (sim.bayCountIn(z) * minutes) * 100.0 : 0.0;
        zones += (z ? string(", ") : string("")) + zoneName(z) + " " + oneDecimal(percent) + "%";
        occupied += sim.occupied(z);
        bays += sim.bayCountIn(z);
    }
    text += "Bay utilization: " + zones + ", overall " +
            oneDecimal(bays ? occupied / (bays * minutes) * 100.0 : 0) + "%\n";
    double nurse = sim.nurseTotal() ? sim.busyMinutes(NURSE) / (sim.nurseTotal() * minutes) * 100.0 : 0.0;
    double doc = sim.doctorTotal() ? sim.busyMinutes(DOCTOR) / (sim.doctorTotal() * minutes) * 100.0 : 0.0;
    text += "Clinician utilization: nurses " + oneDecimal(nurse) + "%, physicians " + oneDecimal(doc) + "%\n";
    text += "Escalated: " + to_string(sim.escalated) + " patient(s), LWBS rate " +
            oneDecimal(total ? (double)lwbs / total * 100.0 : 0) + "%\n";
    return text;
}

void printUsage() {
    cout << "usage: er_sim <input file> [--interactive] [--output <file>]\n";
}

int main(int argc, char** argv) {
    string inputPath;
    string outputPath = "output.txt";
    bool interactive = false;
    for (int i = 1; i < argc; i++) {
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
    ERSimulator sim;
    try {
        readInput(inputPath, sim);
    } catch (const exception& error) {
        cerr << "error: could not read " << inputPath << ": " << error.what() << "\n";
        return 1;
    }
    if (interactive) sim.runInteractive();
    else sim.run();
    string summary = summaryText(sim);
    string records = recordsText(sim);
    ofstream out(outputPath.c_str());
    if (!out) {
        cerr << "error: could not write " << outputPath << "\n";
        return 1;
    }
    out << records << "\n" << summary;
    cout << summary << "\nFull log written to " << outputPath << "\n";
    return 0;
}

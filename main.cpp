// main.cpp
//
// Hospital Emergency Room & Triage Flow Simulator.
//
// Build:  g++ -std=c++17 -O2 -o er_sim main.cpp
// Run:    ./er_sim sample_input.txt               silent mode, writes output.txt
//         ./er_sim sample_input.txt --interactive  one snapshot per timestep

#include <algorithm>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

#include "simulator.hpp"

namespace {

std::string oneDecimal(double value) {
    std::ostringstream out;
    out << std::fixed << std::setprecision(1) << value;
    return out.str();
}

std::string trim(const std::string& text) {
    std::size_t first = text.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return std::string();
    std::size_t last = text.find_last_not_of(" \t\r\n");
    return text.substr(first, last - first + 1);
}

// ---------------------------------------------------------------------------
// IOManager: reads the input file and writes the patient records and the KPIs.
// ---------------------------------------------------------------------------
class IOManager {
public:
    static void readInput(const std::string& path, ERSimulator& simulator) {
        std::ifstream file(path);
        if (!file) throw std::runtime_error("cannot open the file");

        std::vector<std::string> lines;
        std::string raw;
        while (std::getline(file, raw)) {
            std::size_t comment = raw.find('#');
            if (comment != std::string::npos) raw = raw.substr(0, comment);
            std::string line = trim(raw);
            if (!line.empty()) lines.push_back(line);
        }

        std::size_t position = 0;
        auto next = [&]() -> std::string {
            if (position >= lines.size()) throw std::runtime_error("the input file ended early");
            return lines[position++];
        };

        int resus, acute, fast, nurses, physicians;
        std::istringstream capacity(next());
        capacity >> resus >> acute >> fast >> nurses >> physicians;

        int threshold, breakInterval, breakDuration;
        std::istringstream parameters(next());
        parameters >> threshold >> breakInterval >> breakDuration;

        simulator.configure(resus, acute, fast, nurses, physicians, threshold, breakInterval,
                            breakDuration);

        if (physicians <= 0) throw std::runtime_error("the configuration needs at least one physician");

        int eventCount = std::stoi(next());
        for (int i = 0; i < eventCount; ++i) {
            std::istringstream parts(next());
            std::string code;
            parts >> code;
            if (code == "A") {
                int ts, pid, esi, maxWait, treatment;
                std::string zone;
                parts >> ts >> pid >> esi >> zone >> maxWait >> treatment;
                if (ts < 1) throw std::runtime_error("event at timestep 0: timesteps start at 1");
                Zone arrivalZone = zoneFromName(zone);
                int available = arrivalZone == RESUS ? resus : arrivalZone == ACUTE ? acute : fast;
                if (available <= 0) {
                    throw std::runtime_error("patient " + std::to_string(pid) + " needs a " + zone +
                                             " bay but the configuration has none");
                }
                simulator.addEvent(new ArrivalEvent(ts, pid, esi, arrivalZone, maxWait, treatment));
            } else if (code == "D") {
                int ts, pid, duration;
                parts >> ts >> pid >> duration;
                if (ts < 1) throw std::runtime_error("event at timestep 0: timesteps start at 1");
                simulator.addEvent(new DiagnosticEvent(ts, pid, duration));
            } else if (code == "L") {
                int ts, pid;
                parts >> ts >> pid;
                if (ts < 1) throw std::runtime_error("event at timestep 0: timesteps start at 1");
                simulator.addEvent(new LeaveEvent(ts, pid));
            } else {
                throw std::runtime_error("unknown event code: " + code);
            }
        }
    }

    static std::vector<std::string> patientLines(const ERSimulator& simulator) {
        std::vector<Patient*> records = simulator.completed();
        std::sort(records.begin(), records.end(), [](Patient* a, Patient* b) {
            if (a->departure() != b->departure()) return a->departure() < b->departure();
            return a->pid() < b->pid();
        });
        std::vector<std::string> lines;
        for (std::size_t i = 0; i < records.size(); ++i) {
            Patient& patient = *records[i];
            lines.push_back(std::to_string(patient.departure()) + " " + std::to_string(patient.pid()) +
                            " " + std::to_string(patient.esi()) + " " +
                            std::to_string(patient.arrival()) + " " +
                            std::to_string(patient.waitingTime()) + " " +
                            std::to_string(patient.serviceTime()) + " " +
                            statusName(patient.status()));
        }
        return lines;
    }

    static std::vector<std::string> summaryLines(const ERSimulator& simulator) {
        std::vector<std::string> lines;
        const std::vector<Patient*>& records = simulator.completed();
        int discharged = 0;
        int lwbs = 0;
        int perEsi[6] = {0, 0, 0, 0, 0, 0};
        double waitSum[6] = {0, 0, 0, 0, 0, 0};
        double waitTotal = 0;
        double serviceTotal = 0;
        for (std::size_t i = 0; i < records.size(); ++i) {
            Patient& patient = *records[i];
            if (patient.status() == DISCHARGED) ++discharged; else ++lwbs;
            ++perEsi[patient.esi()];
            waitSum[patient.esi()] += patient.waitingTime();
            waitTotal += patient.waitingTime();
            serviceTotal += patient.serviceTime();
        }
        int total = static_cast<int>(records.size());
        double minutes = simulator.totalMinutes() > 0 ? simulator.totalMinutes() : 1;

        lines.push_back("=== SUMMARY ===");
        std::string counts = "Patients: " + std::to_string(total) + "  (ESI 1: " +
                             std::to_string(perEsi[1]) + ", ESI 2: " + std::to_string(perEsi[2]) +
                             ", ESI 3: " + std::to_string(perEsi[3]) + ", ESI 4: " +
                             std::to_string(perEsi[4]) + ", ESI 5: " + std::to_string(perEsi[5]) + ")";
        lines.push_back(counts);
        lines.push_back("Discharged: " + std::to_string(discharged) + ", Left_LWBS: " +
                        std::to_string(lwbs));

        double averageWait = total > 0 ? waitTotal / total : 0.0;
        std::string perLevel;
        for (int esi = 1; esi <= 5; ++esi) {
            if (esi > 1) perLevel += ", ";
            perLevel += std::to_string(esi) + ": ";
            perLevel += perEsi[esi] > 0 ? oneDecimal(waitSum[esi] / perEsi[esi]) : "-";
        }
        lines.push_back("Waiting time: average " + oneDecimal(averageWait) + ", by ESI " + perLevel);
        lines.push_back("Service time: average " +
                        oneDecimal(total > 0 ? serviceTotal / total : 0.0));

        std::string zones;
        double occupiedTotal = 0;
        int baysTotal = 0;
        for (int z = 0; z < ZONE_COUNT; ++z) {
            Zone zone = static_cast<Zone>(z);
            double percent = simulator.baysIn(zone) > 0
                                 ? simulator.occupiedMinutes(zone) / (simulator.baysIn(zone) * minutes) * 100.0
                                 : 0.0;
            if (z > 0) zones += ", ";
            zones += zoneName(zone) + " " + oneDecimal(percent) + "%";
            occupiedTotal += simulator.occupiedMinutes(zone);
            baysTotal += simulator.baysIn(zone);
        }
        double overall = baysTotal > 0 ? occupiedTotal / (baysTotal * minutes) * 100.0 : 0.0;
        lines.push_back("Bay utilization: " + zones + ", overall " + oneDecimal(overall) + "%");

        double nursePercent = simulator.nurseCount() > 0
                                  ? simulator.busyMinutes(TRIAGE_NURSE) /
                                        (simulator.nurseCount() * minutes) * 100.0
                                  : 0.0;
        double physicianPercent = simulator.physicianCount() > 0
                                      ? simulator.busyMinutes(PHYSICIAN) /
                                            (simulator.physicianCount() * minutes) * 100.0
                                      : 0.0;
        lines.push_back("Clinician utilization: nurses " + oneDecimal(nursePercent) +
                        "%, physicians " + oneDecimal(physicianPercent) + "%");

        double lwbsRate = total > 0 ? static_cast<double>(lwbs) / total * 100.0 : 0.0;
        lines.push_back("Escalated: " + std::to_string(simulator.escalatedCount()) +
                        " patient(s), LWBS rate " + oneDecimal(lwbsRate) + "%");
        return lines;
    }
};

// ---------------------------------------------------------------------------
// UI: the interactive console.
// ---------------------------------------------------------------------------
class UI {
public:
    explicit UI(ERSimulator& simulator) : simulator_(simulator) {}

    void run() {
        while (simulator_.runStep()) {
            show();
            std::cout << "Press Enter for the next minute, or q to stop: " << std::flush;
            std::string answer;
            if (!std::getline(std::cin, answer)) {
                std::cout << "\n";
                return;
            }
            std::string command = trim(answer);
            if (command == "q" || command == "Q") {
                std::cout << "Stopped early. The output file holds everything that ran.\n";
                return;
            }
        }
    }

private:
    void show() {
        ERSimulator& simulator = simulator_;
        std::cout << "\n===== MINUTE " << simulator.clock() << " =====\n";
        std::cout << "Active patients: " << simulator.activeCount()
                  << ", waiting: " << simulator.waitingCount() << "\n";

        std::cout << "Bays:\n";
        for (int z = 0; z < ZONE_COUNT; ++z) {
            Zone zone = static_cast<Zone>(z);
            std::cout << "  " << zoneName(zone) << ":";
            bool any = false;
            for (std::size_t i = 0; i < simulator.bays().size(); ++i) {
                const TreatmentBay& bay = simulator.bays()[i];
                if (bay.zone() != zone) continue;
                any = true;
                std::cout << "  bay " << bay.id() << " ";
                if (bay.status() == BAY_FREE) std::cout << "Free";
                else if (bay.status() == BAY_CLEANING) std::cout << "Cleaning(" << bay.remaining() << ")";
                else std::cout << "P" << bay.patientId() << "(" << bay.remaining() << ")";
            }
            if (!any) std::cout << "  none";
            std::cout << "\n";
        }

        std::cout << "Waiting queues:\n";
        for (int z = 0; z < ZONE_COUNT; ++z) {
            Zone zone = static_cast<Zone>(z);
            std::cout << "  " << zoneName(zone) << ":";
            std::vector<int> waiting = simulator.zoneQueue(zone).sortedItems();
            if (waiting.empty()) {
                std::cout << "  empty";
            } else {
                int shown = 0;
                for (std::size_t i = 0; i < waiting.size() && shown < 3; ++i, ++shown) {
                    Patient* patient = nullptr;
                    for (std::size_t p = 0; p < simulator.patients().size(); ++p) {
                        if (simulator.patients()[p]->pid() == waiting[i]) patient = simulator.patients()[p].get();
                    }
                    if (patient == nullptr) continue;
                    std::cout << "  " << patient->pid() << " score "
                              << patient->priorityScore(simulator.clock(), simulator.escalationThreshold());
                }
            }
            std::cout << "\n";
        }

        std::cout << "Clinicians:\n";
        printClinicians("  nurses", simulator.nurses());
        printClinicians("  physicians", simulator.physicians());

        std::cout << "This minute:\n";
        if (simulator.stepLines().empty()) std::cout << "  nothing\n";
        for (std::size_t i = 0; i < simulator.stepLines().size(); ++i) {
            std::cout << "  " << simulator.stepLines()[i] << "\n";
        }
    }

    void printClinicians(const std::string& label, const std::vector<Clinician>& clinicians) {
        std::cout << label << ":";
        for (std::size_t i = 0; i < clinicians.size(); ++i) {
            const Clinician& clinician = clinicians[i];
            std::cout << "  " << clinician.id() << " ";
            if (clinician.status() == AVAILABLE) std::cout << "Available";
            else if (clinician.status() == ON_BREAK) std::cout << "On_Break";
            else std::cout << "Busy(P" << clinician.patientId() << ")";
        }
        std::cout << "\n";
    }

    ERSimulator& simulator_;
};

void printUsage() {
    std::cout << "usage: er_sim <input file> [--interactive] [--output <file>]\n";
}

}  // namespace

int main(int argc, char** argv) {
    std::string inputPath;
    std::string outputPath = "output.txt";
    bool interactive = false;

    for (int i = 1; i < argc; ++i) {
        std::string argument = argv[i];
        if (argument == "--interactive") {
            interactive = true;
        } else if (argument == "--output") {
            if (i + 1 >= argc) {
                std::cerr << "error: --output needs a file name\n";
                return 1;
            }
            outputPath = argv[++i];
        } else if (argument == "--help" || argument == "-h") {
            printUsage();
            return 0;
        } else if (!argument.empty() && argument[0] == '-') {
            std::cerr << "error: unknown option " << argument << "\n";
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
    } catch (const std::exception& error) {
        std::cerr << "error: could not read " << inputPath << ": " << error.what() << "\n";
        return 1;
    }

    if (interactive) {
        UI(simulator).run();
    } else {
        simulator.run();
    }

    std::vector<std::string> summary = IOManager::summaryLines(simulator);
    std::vector<std::string> fileLines = IOManager::patientLines(simulator);
    fileLines.push_back("");
    fileLines.insert(fileLines.end(), summary.begin(), summary.end());

    std::ofstream out(outputPath);
    if (!out) {
        std::cerr << "error: could not write " << outputPath << "\n";
        return 1;
    }
    for (std::size_t i = 0; i < fileLines.size(); ++i) out << fileLines[i] << "\n";

    for (std::size_t i = 0; i < summary.size(); ++i) std::cout << summary[i] << "\n";
    std::cout << "\nFull log written to " << outputPath << "\n";
    return 0;
}

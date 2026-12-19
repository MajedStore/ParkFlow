// Otopark uygulamasi: araclar, rezervasyonlar, doluluk ve hareket.
// Yer ve rota kararlari yalnizca ParkISA islemcisinin ciktisindan alinir.
#pragma once
#include <deque>
#include <memory>
#include <random>
#include <string>
#include <vector>
#include "simulation/pipeline.h"
#include "lot.h"

namespace pf {

enum class SpaceState { FREE, RESERVED, OCCUPIED, OUT_OF_SERVICE };
enum class VehicleState { ENROUTE, PARKED, WAITING, LEAVING };

struct Vehicle {
    int id = 0; std::string plate;
    VehicleState state = VehicleState::WAITING;
    int space = -1;                              // rezerve edilen / park edilen yer
    int node = -1;                               // bulundugu ya da ulasmakta oldugu dugum
    struct Point { double x, y; int node; };     // node=-1: dugum degil (yer ya da yol uzeri konum)
    std::vector<Point> path; std::vector<double> len;   // len[i]: path[i] -> path[i+1]
    size_t seg = 0; double pos = 0;              // hangi parcada, parcada kac metre
    int distance = 0; uint64_t cycles = 0;
    double x = 0, y = 0, heading = 0;
    int gate = -1;                               // girisi henuz kullanmadiysa giris numarasi
    double hold = 0;                             // giris kapisinda sira bekleme suresi (s); yer atamasini etkilemez
};

class ParkingSystem {
public:
    explicit ParkingSystem(const Models& models);
    void reset(const std::string& preset, double occupancy);
    void setMode(Mode m) { mode_ = m; }
    void setAuto(bool on) { auto_ = on; nextAuto_ = 0; }
    void setSpeed(double s) { speed_ = s < 0.25 ? 0.25 : s > 8 ? 8 : s; }

    void arrive(int entrance);                               // yeni arac; yer ve rota islemcide hesaplanir
    void spaceAction(int space, const std::string& action);  // release | occupy | block | unblock
    void toggleEdge(int edge);
    void traffic(int arrivals, int departures);
    void tick(double dtSeconds);

    // Akademik ekranlarin kullandigi problem: son yer atamasinin girdisi, yoksa o anki otopark durumu.
    AllocationProblem currentProblem() const;
    std::string mapJson() const;
    std::string stateJson() const;

    const Lot& lot() const { return lot_; }
    const std::vector<SpaceState>& spaces() const { return space_; }
    const std::vector<Vehicle>& vehicles() const { return veh_; }
    int count(SpaceState s) const;
    int waiting() const;
    Mode mode() const { return mode_; }

private:
    bool allocate(Vehicle& v);                               // islemciyi calistirir, yeri rezerve eder
    bool routeToExit(Vehicle& v);
    void setPath(Vehicle& v, const std::vector<int>& nodes, const Vehicle::Point* last, double lastLen);
    void locate(Vehicle& v) const;
    void reroute(Vehicle& v, int blockedEdge);
    void processWaiting();
    void log(const std::string& kind, const std::string& text);
    Vehicle* bySpace(int space);
    int edgeBetween(int a, int b) const;
    std::vector<bool> freeMask() const;

    const Models& models_;
    Lot lot_; std::string preset_;
    std::vector<SpaceState> space_;
    std::vector<Vehicle> veh_;
    struct Event { uint64_t id; std::string kind, text; };
    std::deque<Event> events_; uint64_t eventId_ = 0;
    Mode mode_ = Mode::C;
    bool auto_ = false; double nextAuto_ = 0, speed_ = 1;
    double clock_ = 0; std::vector<double> gateFree_;    // giris kapisi araclari tek tek birakir
    void holdAtGate(Vehicle& v);
    int nextId_ = 1;
    std::mt19937 rng_{42};
    std::unique_ptr<AllocationProblem> last_;
    struct Last { bool valid = false; std::string plate, strategy, mode; int space = -1, distance = -1, settled = 0; uint64_t cycles = 0, instructions = 0, load = 0; bool verified = false; double us = 0; } lastRun_;
    uint64_t allocations_ = 0, failed_ = 0, totalDistance_ = 0;
};
}  // namespace pf

// HTTP API: arayuzu otopark sistemine, simulatore ve olcumlere baglar.
#pragma once
#include <chrono>
#include <string>
#include "optimization/models.h"
#include "parking/parking_system.h"
#include "simulation/sim_session.h"
#include "web_server.h"

namespace pf {
class App {
public:
    App(const Models& models, std::string root);
    Response handle(const Request& q);
private:
    Response route(const Request& q);
    std::string isaJson() const;
    std::string programJson(Mode m) const;
    std::string modelJson() const;
    std::string analysisJson() const;
    const Models& models_;
    std::string root_;
    ParkingSystem parking_;
    SimSession sim_;
    std::chrono::steady_clock::time_point last_;
};
}  // namespace pf

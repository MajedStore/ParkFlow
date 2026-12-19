#include "parking_system.h"
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include "server/json.h"

namespace pf {
namespace {
constexpr double SPEED_MPS = 7.0;
constexpr double GATE_GAP_S = 0.9;     // ayni girisden ardisik iki aracin kapidan cikis araligi (~6 m)
constexpr size_t MAX_VEHICLES_WAITING = 30;
const char* spaceName(SpaceState s) { static const char* n[] = {"free", "reserved", "occupied", "blocked"}; return n[int(s)]; }
const char* vehName(VehicleState s) { static const char* n[] = {"enroute", "parked", "waiting", "leaving"}; return n[int(s)]; }
std::string spaceLabel(int s) { return "P" + std::to_string(s + 1); }
}  // namespace

ParkingSystem::ParkingSystem(const Models& models) : models_(models) { reset("orta", 0.45); }

void ParkingSystem::reset(const std::string& preset, double occ) {
    preset_ = preset; lot_ = Lot::preset(preset);
    space_.assign(lot_.spaces.size(), SpaceState::FREE);
    veh_.clear(); events_.clear(); last_.reset(); lastRun_ = {}; nextId_ = 1; rng_.seed(42); auto_ = false;
    clock_ = 0; gateFree_.assign(lot_.entrances.size(), 0.0);
    allocations_ = failed_ = totalDistance_ = 0;
    std::vector<int> ord(space_.size());
    for (size_t i = 0; i < ord.size(); ++i) ord[i] = int(i);
    for (size_t i = ord.size(); i > 1; --i) std::swap(ord[i - 1], ord[rng_() % i]);
    occ = std::min(1.0, std::max(0.0, occ));
    for (size_t i = 0; i < size_t(std::lround(occ * double(ord.size()))); ++i) space_[size_t(ord[i])] = SpaceState::OCCUPIED;
    log("sistem", lot_.name + " otopark hazır, doluluk %" + std::to_string(int(std::lround(occ * 100))));
}

void ParkingSystem::log(const std::string& k, const std::string& t) {
    events_.push_front({++eventId_, k, t});
    if (events_.size() > 40) events_.pop_back();
}
int ParkingSystem::count(SpaceState s) const { return int(std::count(space_.begin(), space_.end(), s)); }
int ParkingSystem::waiting() const { return int(std::count_if(veh_.begin(), veh_.end(), [](const Vehicle& v) { return v.state == VehicleState::WAITING; })); }
std::vector<bool> ParkingSystem::freeMask() const {
    std::vector<bool> m; for (SpaceState s : space_) m.push_back(s == SpaceState::FREE); return m;
}
Vehicle* ParkingSystem::bySpace(int s) {
    for (Vehicle& v : veh_) if (v.space == s && v.state != VehicleState::LEAVING) return &v;
    return nullptr;
}
int ParkingSystem::edgeBetween(int a, int b) const {
    for (size_t i = 0; i < lot_.edges.size(); ++i) {
        const LotEdge& e = lot_.edges[i];
        if ((e.a == a && e.b == b) || (e.a == b && e.b == a)) return int(i);
    }
    return -1;
}
AllocationProblem ParkingSystem::currentProblem() const { return last_ ? *last_ : makeProblem(lot_, lot_.entrances[0], freeMask()); }

// Araci bulundugu noktadan baslayip verilen dugumlerden gecen yola koyar.
void ParkingSystem::setPath(Vehicle& v, const std::vector<int>& nodes, const Vehicle::Point* last, double lastLen) {
    std::vector<Vehicle::Point> pts{{v.x, v.y, -1}}; std::vector<double> len;
    for (size_t i = 0; i < nodes.size(); ++i) {
        const LotNode& n = lot_.nodes[size_t(nodes[i])];
        len.push_back(i == 0 ? std::hypot(n.x - v.x, n.y - v.y) : double(lot_.edges[size_t(edgeBetween(nodes[i - 1], nodes[i]))].weight));
        pts.push_back({n.x, n.y, nodes[i]});
    }
    if (last) { pts.push_back(*last); len.push_back(lastLen); }
    v.path = pts; v.len = len; v.seg = 0; v.pos = 0;
    locate(v);
}
void ParkingSystem::locate(Vehicle& v) const {
    if (v.path.empty()) return;
    const size_t i = std::min(v.seg, v.path.size() - 1);
    if (i + 1 >= v.path.size()) { v.x = v.path.back().x; v.y = v.path.back().y; return; }
    const double f = v.len[i] > 0 ? std::min(1.0, v.pos / v.len[i]) : 1.0;
    const auto &a = v.path[i], &b = v.path[i + 1];
    v.x = a.x + (b.x - a.x) * f; v.y = a.y + (b.y - a.y) * f;
    if (a.x != b.x || a.y != b.y) v.heading = std::atan2(b.y - a.y, b.x - a.x) * 180 / 3.14159265358979;
}

bool ParkingSystem::allocate(Vehicle& v) {
    const AllocationProblem p = makeProblem(lot_, v.node, freeMask());
    const RunResult r = runMode(p, mode_, &models_);
    last_ = std::make_unique<AllocationProblem>(p);
    if (!r.fault.empty()) { log("hata", v.plate + ": işlemci hatası: " + r.fault); return false; }
    const std::string bad = validateResult(p, r.result);
    if (!bad.empty()) { log("hata", v.plate + ": geçersiz sonuç reddedildi: " + bad); return false; }
    lastRun_ = {true, v.plate, mode_ == Mode::A ? "Geleneksel" : r.config.strategy.code(), modeName(mode_), r.result.target, r.result.distance, r.settledNodes,
                r.metrics.ctr.cycles, r.metrics.ctr.executed, r.metrics.loadCycles, r.result.sameAs(solveReference(p)), r.metrics.totalUs};
    ++allocations_;
    v.cycles = r.metrics.ctr.cycles;
    if (r.result.target < 0) { ++failed_; return false; }
    const int s = r.result.target;
    space_[size_t(s)] = SpaceState::RESERVED;                     // ayni yer ikinci kez atanamaz
    v.space = s; v.distance = r.result.distance; v.state = VehicleState::ENROUTE; totalDistance_ += uint64_t(r.result.distance);
    const LotSpace& sp = lot_.spaces[size_t(s)];
    const Vehicle::Point end{sp.x, sp.y, -1};
    setPath(v, r.result.route, &end, sp.weight);
    if (v.gate >= 0) holdAtGate(v);
    log("atama", v.plate + " → " + spaceLabel(s) + ", rota " + std::to_string(v.distance) + " m, " + std::to_string(v.cycles) + " döngü (Mod " + modeName(mode_) + ")");
    return true;
}

// Cikisa rota da ayni ParkISA programiyla bulunur: hedefler park yerleri yerine cikis kapilaridir.
bool ParkingSystem::routeToExit(Vehicle& v) {
    AllocationProblem p = makeProblem(lot_, v.node, freeMask());
    p.targets.clear();
    for (int e : lot_.exits) p.targets.push_back({e, 1, true});
    const RunResult r = runMode(p, mode_, &models_);
    if (!r.fault.empty() || r.result.target < 0 || !validateResult(p, r.result).empty()) return false;
    v.distance = r.result.distance;
    setPath(v, r.result.route, nullptr, 0);
    return true;
}

// Yalnizca hareketin baslama anini ayarlar: yer ve rota zaten hesaplanmistir.
void ParkingSystem::holdAtGate(Vehicle& v) {
    if (size_t(v.gate) >= gateFree_.size()) { v.gate = -1; return; }
    const double start = std::max(clock_, gateFree_[size_t(v.gate)]);
    v.hold = start - clock_; gateFree_[size_t(v.gate)] = start + GATE_GAP_S; v.gate = -1;
}

void ParkingSystem::arrive(int entrance) {
    if (entrance < 0 || entrance >= int(lot_.entrances.size())) throw std::runtime_error("geçersiz giriş");
    if (size_t(waiting()) >= MAX_VEHICLES_WAITING) throw std::runtime_error("bekleme kuyruğu dolu");
    Vehicle v; v.id = nextId_++;
    v.plate = "34 PF " + std::to_string(100 + v.id);
    v.node = lot_.entrances[size_t(entrance)]; v.gate = entrance;
    v.x = lot_.nodes[size_t(v.node)].x; v.y = lot_.nodes[size_t(v.node)].y;
    v.path = {{v.x, v.y, v.node}};
    if (!allocate(v)) log("bekleme", v.plate + " için ulaşılabilir boş yer yok, araç bekliyor");
    veh_.push_back(v);
}

void ParkingSystem::processWaiting() {
    for (Vehicle& v : veh_) {
        if (v.state == VehicleState::WAITING) {
            if (count(SpaceState::FREE) == 0) break;
            allocate(v);
        } else if (v.state == VehicleState::LEAVING && v.path.size() <= 1) routeToExit(v);
    }
}

void ParkingSystem::spaceAction(int s, const std::string& a) {
    if (s < 0 || s >= int(space_.size())) throw std::runtime_error("geçersiz park yeri");
    SpaceState& st = space_[size_t(s)];
    Vehicle* v = bySpace(s);
    if (a == "release") {
        if (st != SpaceState::OCCUPIED) throw std::runtime_error("yalnızca dolu bir yer boşaltılabilir");
        Vehicle nv;
        if (!v) { nv.id = nextId_++; nv.plate = "34 PF " + std::to_string(100 + nv.id); veh_.push_back(nv); v = &veh_.back(); }
        const LotSpace& sp = lot_.spaces[size_t(s)];
        v->state = VehicleState::LEAVING; v->space = -1; v->node = sp.node; v->x = sp.x; v->y = sp.y; v->path = {{sp.x, sp.y, -1}}; v->len.clear();
        st = SpaceState::FREE;
        log("ayrılış", v->plate + " " + spaceLabel(s) + " yerinden ayrıldı");
        if (!routeToExit(*v)) log("uyarı", v->plate + " için çıkış yolu kapalı, araç bekliyor");
        processWaiting();
    } else if (a == "occupy" || a == "block") {
        if (st == SpaceState::OCCUPIED || st == SpaceState::OUT_OF_SERVICE) throw std::runtime_error("yer zaten kullanılamaz durumda");
        const bool reserved = st == SpaceState::RESERVED;
        st = a == "occupy" ? SpaceState::OCCUPIED : SpaceState::OUT_OF_SERVICE;
        log("durum", spaceLabel(s) + (a == "occupy" ? " dolu olarak işaretlendi" : " hizmet dışı bırakıldı"));
        if (reserved && v) reroute(*v, -1);
    } else if (a == "unblock") {
        if (st != SpaceState::OUT_OF_SERVICE) throw std::runtime_error("yer hizmet dışı değil");
        st = SpaceState::FREE; log("durum", spaceLabel(s) + " yeniden hizmette");
        processWaiting();
    } else throw std::runtime_error("bilinmeyen işlem");
}

// Arac, bulundugu parcanin sonundaki dugumden (o yol kapandiysa geldigi dugumden) yeniden rotalanir.
void ParkingSystem::reroute(Vehicle& v, int blocked) {
    const size_t i = v.seg;
    int from = v.node;
    if (i + 1 < v.path.size()) {
        const int a = v.path[i].node, b = v.path[i + 1].node;
        from = b >= 0 ? b : a >= 0 ? a : v.node;
        if (a >= 0 && b >= 0 && blocked >= 0 && edgeBetween(a, b) == blocked) from = a;
    }
    v.node = from;
    if (v.state == VehicleState::LEAVING) { if (!routeToExit(v)) { v.path = {{v.x, v.y, -1}}; v.len.clear(); v.seg = 0; } return; }
    if (v.space >= 0 && space_[size_t(v.space)] == SpaceState::RESERVED) space_[size_t(v.space)] = SpaceState::FREE;
    v.space = -1; v.state = VehicleState::WAITING;
    log("yeniden rota", v.plate + " için rota yeniden hesaplanıyor");
    if (!allocate(v)) { setPath(v, {from}, nullptr, 0); log("bekleme", v.plate + " için şu an ulaşılabilir yer yok"); }
}

void ParkingSystem::toggleEdge(int id) {
    if (id < 0 || id >= int(lot_.edges.size())) throw std::runtime_error("geçersiz yol");
    LotEdge& e = lot_.edges[size_t(id)];
    e.blocked = !e.blocked;
    log("yol", std::string("Yol ") + std::to_string(e.a) + "–" + std::to_string(e.b) + (e.blocked ? " kapatıldı" : " açıldı"));
    if (!e.blocked) { processWaiting(); return; }
    for (Vehicle& v : veh_) {
        if (v.state != VehicleState::ENROUTE && v.state != VehicleState::LEAVING) continue;
        for (size_t i = v.seg; i + 1 < v.path.size(); ++i)
            if (v.path[i].node >= 0 && v.path[i + 1].node >= 0 && edgeBetween(v.path[i].node, v.path[i + 1].node) == id) { reroute(v, id); break; }
    }
    processWaiting();
}

void ParkingSystem::traffic(int arrivals, int departures) {
    arrivals = std::min(std::max(arrivals, 0), 20); departures = std::min(std::max(departures, 0), 20);
    for (int i = 0; i < departures; ++i) {
        std::vector<int> occ; for (size_t s = 0; s < space_.size(); ++s) if (space_[s] == SpaceState::OCCUPIED) occ.push_back(int(s));
        if (occ.empty()) break;
        spaceAction(occ[rng_() % occ.size()], "release");
    }
    for (int i = 0; i < arrivals && size_t(waiting()) < MAX_VEHICLES_WAITING; ++i) arrive(int(rng_() % lot_.entrances.size()));
}

void ParkingSystem::tick(double dt) {
    dt = std::min(dt, 1.0) * speed_;
    clock_ += dt;
    if (auto_ && (nextAuto_ -= dt) <= 0) {
        nextAuto_ = 1.5 + double(rng_() % 2500) / 1000.0;
        const double full = double(count(SpaceState::OCCUPIED)) / double(space_.size());
        const bool leave = double(rng_() % 1000) / 1000.0 < full * 0.75;     // doluluk arttikca ayrilis olasiligi artar
        traffic(leave ? 0 : 1, leave ? 1 : 0);
    }
    for (Vehicle& v : veh_) {
        if (v.state == VehicleState::PARKED) continue;
        double active = dt;
        if (v.hold > 0) { active = std::max(0.0, dt - v.hold); v.hold = std::max(0.0, v.hold - dt); }
        double move = SPEED_MPS * active;
        while (v.seg + 1 < v.path.size() && move > 0) {
            const double rest = v.len[v.seg] - v.pos;
            if (move < rest) { v.pos += move; move = 0; }
            else { move -= rest; ++v.seg; v.pos = 0; if (v.path[v.seg].node >= 0) v.node = v.path[v.seg].node; }
        }
        locate(v);
        if (v.state == VehicleState::ENROUTE && v.seg + 1 >= v.path.size()) {
            v.state = VehicleState::PARKED; space_[size_t(v.space)] = SpaceState::OCCUPIED; v.path.clear(); v.len.clear();
            log("park", v.plate + " " + spaceLabel(v.space) + " yerine park etti");
        }
    }
    veh_.erase(std::remove_if(veh_.begin(), veh_.end(), [&](const Vehicle& v) {
        return v.state == VehicleState::LEAVING && v.path.size() > 1 && v.seg + 1 >= v.path.size(); }), veh_.end());
}

std::string ParkingSystem::mapJson() const {
    Json j; j.obj().kv("name", lot_.name).kv("preset", preset_).key("nodes").arr();
    static const char* kinds[] = {"junction", "lane", "entrance", "exit"};
    for (const LotNode& n : lot_.nodes) j.obj().kv("x", n.x).kv("y", n.y).kv("kind", kinds[int(n.kind)]).end();
    j.end().key("edges").arr();
    for (const LotEdge& e : lot_.edges) j.obj().kv("a", e.a).kv("b", e.b).kv("w", e.weight).end();
    j.end().key("spaces").arr();
    for (const LotSpace& s : lot_.spaces) j.obj().kv("x", s.x).kv("y", s.y).kv("up", s.up).kv("node", s.node).end();
    j.end().key("entrances").arr(); for (int e : lot_.entrances) j.val(e);
    return j.end().end().str();
}

std::string ParkingSystem::stateJson() const {
    Json j; j.obj().kv("preset", preset_).kv("mode", modeName(mode_)).kv("auto", auto_).kv("speed", speed_);
    j.key("stats").obj().kv("total", space_.size()).kv("free", count(SpaceState::FREE)).kv("occupied", count(SpaceState::OCCUPIED)).kv("reserved", count(SpaceState::RESERVED))
        .kv("blocked", count(SpaceState::OUT_OF_SERVICE)).kv("waiting", waiting()).kv("allocations", allocations_).kv("failed", failed_)
        .kv("avgDistance", allocations_ > failed_ ? double(totalDistance_) / double(allocations_ - failed_) : 0.0).end();
    j.key("spaces").arr(); for (SpaceState s : space_) j.val(spaceName(s));
    j.end().key("edges").arr(); for (const LotEdge& e : lot_.edges) j.val(e.blocked);
    j.end().key("vehicles").arr();
    for (const Vehicle& v : veh_) {
        if (v.state == VehicleState::PARKED) continue;
        j.obj().kv("id", v.id).kv("plate", v.plate).kv("state", vehName(v.state)).kv("space", v.space).kv("x", v.x).kv("y", v.y).kv("heading", v.heading).kv("distance", v.distance).kv("cycles", v.cycles).kv("queued", v.hold > 0);
        j.key("route").arr().arr().val(v.x).val(v.y).end();
        for (size_t i = v.seg + 1; i < v.path.size(); ++i) j.arr().val(v.path[i].x).val(v.path[i].y).end();
        j.end().end();
    }
    j.end().key("plates").obj();                       // park halindeki araclarin yeri
    for (const Vehicle& v : veh_) if (v.state == VehicleState::PARKED) j.kv(std::to_string(v.space), v.plate);
    j.end().key("events").arr(); for (const Event& e : events_) j.obj().kv("id", e.id).kv("kind", e.kind).kv("text", e.text).end();
    j.end();
    if (lastRun_.valid)
        j.key("last").obj().kv("plate", lastRun_.plate).kv("mode", lastRun_.mode).kv("strategy", lastRun_.strategy).kv("space", lastRun_.space).kv("distance", lastRun_.distance)
            .kv("settled", lastRun_.settled).kv("cycles", lastRun_.cycles).kv("instructions", lastRun_.instructions).kv("load", lastRun_.load).kv("verified", lastRun_.verified).kv("us", lastRun_.us).end();
    return j.end().str();
}
}  // namespace pf

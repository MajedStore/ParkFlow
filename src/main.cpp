// ParkFlow komut satiri:  parkflow [serve|train|bench|asm dosya]  [--port N] [--root klasor] [--open]
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>
#include "benchmark/benchmark.h"
#include "server/api.h"
#ifdef _WIN32
#include <windows.h>
#endif

int main(int argc, char** argv) {
    using namespace pf;
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
#endif
    std::string cmd = "serve", root = ".", file; int port = 8090; bool open = false;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "--port" && i + 1 < argc) port = std::atoi(argv[++i]);
        else if (a == "--root" && i + 1 < argc) root = argv[++i];
        else if (a == "--open") open = true;
        else if (a == "serve" || a == "train" || a == "bench" || a == "asm") cmd = a;
        else file = a;
    }
    if (!file.empty() && cmd != "asm") {   // taninmayan arguman sunucuyu baslatmasin
        std::cout << "Kullanim: parkflow [serve|train|bench|asm dosya] [--port N] [--root klasor] [--open]\n";
        return file == "help" || file == "--help" || file == "-h" ? 0 : 2;
    }
    try {
        if (cmd == "train") { trainAndEvaluate(root, 2000, 500, 500); return 0; }
        if (cmd == "asm") {
            std::ifstream f(file); if (!f) { std::cerr << "dosya acilamadi: " << file << "\n"; return 1; }
            const AssembledProgram p = assemble(std::string(std::istreambuf_iterator<char>(f), {}));
            for (size_t i = 0; i < p.words.size(); ++i) std::printf("%04X  %08X  %s\n", unsigned(i * 4), unsigned(p.words[i]), p.lines[i].text.c_str());
            return 0;
        }
        Models models;
        if (const std::string w = models.load(root); !w.empty()) std::cerr << "UYARI: " << w << "Once 'parkflow train' calistirin.\n";
        if (cmd == "bench") {
            const std::string j = runBenchmark(models, root);
            std::ofstream(root + "/data/benchmark.json", std::ios::binary) << j;
            std::cout << "data/benchmark.json ve data/controlled_test.csv yazildi\n"; return 0;
        }
        App app(models, root);
        return serve(port, root + "/web", [&](const Request& q) { return app.handle(q); }, [&](const std::string& url) {
            std::cout << "ParkFlow calisiyor: " << url << "\nDurdurmak icin Ctrl+C\n" << std::flush;
#ifdef _WIN32
            if (open) ShellExecuteA(nullptr, "open", url.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
#else
            if (open && std::system(("xdg-open " + url + " >/dev/null 2>&1 &").c_str())) {}
#endif
        });
    } catch (const std::exception& e) { std::cerr << "HATA: " << e.what() << "\n"; return 1; }
}

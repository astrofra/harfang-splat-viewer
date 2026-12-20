// Explicit integration check, never registered in the unattended CTest suite.
#include "document.h"
#include <foundation/string.h>
#include <chrono>
#include <iostream>
#include <thread>

#ifdef _WIN32
int wmain(int argc, wchar_t **argv) {
    auto arg = [&](int i) { return hg::wchar_to_utf8(argv[i]); };
#else
int main(int argc, char **argv) {
    auto arg = [&](int i) { return std::string(argv[i]); };
#endif
    if (argc != 4 && argc != 5) {
        std::cerr << "train_smoke <opensplat|-> <project> <new.ply> [cpu|full]\n";
        return 2;
    }
    viewer::TrainingRequest r;
    if (arg(1) != "-") r.executable = arg(1);
    r.project = arg(2);
    r.destination = arg(3);
    if (argc == 4 || arg(4) != "full") {
        r.cpu = argc == 5 && arg(4) == "cpu";
        r.iterations = r.cpu ? 3 : 2000;
        r.budget = 250000;
        r.downscale = r.cpu ? 4 : 2;
        r.degree = 1;
    }
    viewer::Document doc("");
    doc.train(r);
    viewer::Operation result = viewer::Operation::idle;
    std::string previous;
    while (doc.busy()) {
        auto status = doc.training_status();
        auto stage = std::string(doc.stage()) + " " + status.backend + " " + std::to_string(status.step);
        if (previous != stage) std::cout << doc.elapsed() << " s  " << stage << " loss " << status.loss << std::endl;
        previous = stage;
        result = doc.poll(1.5f);
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
    auto status = doc.training_status();
    if (result != viewer::Operation::opening || !doc.original || !doc.original->count || doc.original->degree != r.degree) {
        std::cerr << doc.error << "\n" << doc.recovery_file() << "\n" << status.log << std::endl;
        return 1;
    }
    std::cout << status.executable << "\n" << status.version << " " << status.backend << " " << status.command << "\n"
              << doc.training_summary << "\n" << doc.source_bytes << " bytes\n";
    return 0;
}

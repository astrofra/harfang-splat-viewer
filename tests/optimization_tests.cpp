#include "document.h"
#include "splat_io.h"

#include <foundation/dir.h>
#include <foundation/file.h>
#include <foundation/path_tools.h>
#include <chrono>
#include <cmath>
#include <iostream>
#include <random>
#include <thread>

using namespace viewer;
#define CHECK(condition) do { if (!(condition)) { \
    std::cerr << "Failed at line " << __LINE__ << ": " #condition "\n" << doc.error << "\n"; return 1; \
} } while (false)

static Operation wait(Document &doc) {
    while (doc.busy()) {
        auto result = doc.poll(1.5f);
        if (!doc.busy()) return result;
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    return Operation::idle;
}

int main(int argc, char **argv) {
    if (argc != 6) return 2;
    Document doc(argv[1]);
    const std::string prefix = hg::PathJoin(argv[5], "Viewer test " + std::to_string(std::random_device{}()));
    const auto exported = prefix + ".HGS", ply = prefix + ".ply", fixture = prefix + "-SH3.hgs";
    doc.open(argv[2]);
    CHECK(wait(doc) == Operation::opening);
    const auto original_path = doc.original->path;
    CHECK(doc.original->count == 113648 && doc.recipe.target(113648) == 113648);
    CHECK(doc.source_bytes == doc.original->file_bytes);
    const auto original = read_splats(original_path);
    doc.recipe.max_splats = 50000;
    doc.optimize();
    CHECK(wait(doc) == Operation::optimizing);
    CHECK(doc.selected() == doc.optimized.get() && doc.optimized->count == 50000);
    CHECK(doc.optimized->source_count == 113648 && doc.optimized->degree == 0);
    CHECK(doc.optimized->file_bytes < doc.original->file_bytes);
    std::cout << "Houseplant " << doc.source_bytes << " -> " << doc.optimized->file_bytes << " bytes\n";
    const auto reduced = doc.optimized->path;
    doc.show_result = false;
    CHECK(doc.selected()->count == 113648);
    doc.show_result = true;
    doc.recipe.max_splats = 25000;
    doc.optimize();
    while (doc.busy() && std::string(doc.stage()) != "Running GaussSimplify") {
        doc.poll(1.5f);
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    CHECK(doc.busy());
    std::this_thread::sleep_for(std::chrono::milliseconds(30));
    doc.cancel();
    CHECK(wait(doc) == Operation::idle && doc.error.empty() && doc.optimized->path == reduced);
    CHECK(doc.applied.max_splats == 50000);
    doc.open(argv[4]);
    CHECK(wait(doc) == Operation::idle && !doc.error.empty() && doc.selected()->path == reduced);
    doc.recipe.uniform = true;
    doc.recipe.quantized = false;
    doc.recipe.set_percent(75, 113648);
    CHECK(doc.recipe.max_splats == 85236);
    doc.optimize();
    CHECK(wait(doc) == Operation::optimizing && doc.optimized->count == 85236 && !hg::Exists(reduced.c_str()));
    const auto subset = read_splats(doc.optimized->path);
    for (size_t i = 0; i < subset.count; ++i) {
        const size_t src = (2 * i + 1) * original.count / (2 * subset.count);
        CHECK(std::equal(subset.base.begin() + 16 * i, subset.base.begin() + 16 * (i + 1), original.base.begin() + 16 * src));
    }
    doc.export_as(exported);
    CHECK(wait(doc) == Operation::exporting && read_splats(exported).base == subset.base);
    doc.show_result = false;
    doc.export_as(exported);
    CHECK(wait(doc) == Operation::idle && !doc.error.empty() && read_splats(exported).base == subset.base);
    doc.export_as(argv[2]);
    CHECK(wait(doc) == Operation::idle && !doc.error.empty() && read_splats(argv[2]).base == original.base);
    doc.open(argv[3]);
    CHECK(wait(doc) == Operation::opening && doc.original->count == 113648 && !doc.optimized);
    CHECK(!hg::Exists(original_path.c_str()));
    doc.close();

    // Test an already reduced HGS with a source count larger than the current count.
    auto data = original;
    select_splats(data, 4096, 0);
    data.sh_degree = 3;
    data.normalized = data.antialiased = true;
    data.higher_sh.resize(data.count * 60);
    for (size_t i = 0; i < data.higher_sh.size(); ++i)
        if (i % 4 != 3) data.higher_sh[i] = (int(i % 57) - 28) * 0.001f;
    write_hgs(data, fixture, false);
    doc.open(fixture);
    CHECK(wait(doc) == Operation::opening && doc.recipe.degree == 3 && doc.recipe.target(doc.original->count) == 4096);
    doc.export_as(ply);
    CHECK(wait(doc) == Operation::exporting);
    const auto roundtrip = read_splats(ply);
    CHECK(roundtrip.antialiased && roundtrip.sh_degree == 3 && roundtrip.higher_sh == data.higher_sh);
    for (size_t i = 0; i < data.base.size(); ++i)
        CHECK(std::abs(data.base[i] - roundtrip.base[i]) < 0.00001f);
    doc.recipe.max_splats = 2048;
    doc.optimize();
    CHECK(wait(doc) == Operation::optimizing);
    const auto merged = read_splats(doc.optimized->path);
    CHECK(merged.count == 2048 && merged.source_count == original.count && merged.sh_degree == 3);
    CHECK(merged.antialiased && merged.normalized);
    doc.recipe.uniform = true;
    doc.recipe.degree = 1;
    doc.recipe.quantized = false;
    doc.optimize();
    CHECK(wait(doc) == Operation::optimizing);
    const auto low = read_splats(doc.optimized->path);
    CHECK(low.sh_degree == 1 && low.higher_sh.size() == 2048 * 12);
    for (size_t i = 0; i < low.count; ++i)
        for (size_t k = 0; k < 12; ++k)
            CHECK(low.higher_sh[i * 12 + k] == data.higher_sh[(2 * i + 1) * 60 + k]);
    doc.open(ply);
    CHECK(wait(doc) == Operation::opening && doc.original->degree == 3);
    doc.close();

    Document missing(prefix + "-absent");
    missing.open(fixture);
    CHECK(wait(missing) == Operation::opening);
    for (int cap : {0, 4096, 20000}) {
        missing.recipe.max_splats = cap;
        missing.recipe.degree = 0;
        missing.optimize();
        CHECK(wait(missing) == Operation::optimizing && missing.optimized->count == 4096 && !missing.optimized->degree);
    }
    const auto last = missing.optimized->path;
    missing.recipe.max_splats = 100;
    missing.optimize();
    CHECK(wait(missing) == Operation::idle && !missing.error.empty() && missing.optimized->path == last);
    missing.recipe.uniform = true;
    missing.optimize();
    CHECK(wait(missing) == Operation::optimizing && missing.optimized->count == 100);
    missing.close();
    CHECK(hg::Unlink(exported.c_str()) && hg::Unlink(ply.c_str()) && hg::Unlink(fixture.c_str()));
    std::cout << "Reduction, cancellation, provenance, SH and exports passed.\n";
}

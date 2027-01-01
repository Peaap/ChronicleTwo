#include <iostream>

#include "flow.hpp"
namespace fs = std::filesystem;

int main(int argc, char **argv) {
    if (argc != 3) {
        return 2;
    }
    int ok = 0, fail = 0;
    for (auto &entry : fs::recursive_directory_iterator(argv[1])) {
        auto file = entry.path();
        if (file.extension() != ".flow") {
            continue;
        }
        auto out = fs::path(argv[2]) / file.lexically_relative(argv[1]).replace_extension(".seq");
        try {
            if (fs::exists(out) && fs::last_write_time(file) < fs::last_write_time(out) && fs::last_write_time(argv[0]) < fs::last_write_time(out)) {
                ++ok;
                continue;
            }
            std::ifstream input(file, std::ios::binary);
            if (!input) {
                throw std::runtime_error("cannot read");
            }
            auto tape = sequence::Compiler::compile(std::string(std::istreambuf_iterator<char>(input), {}));
            fs::create_directories(out.parent_path());
            std::ofstream f(out.string() + ".tmp", std::ios::binary);
            tape->save(f);
            f.close();
            if (!f) {
                throw std::runtime_error("cannot flush sequence");
            }
            fs::rename(out.string() + ".tmp", out);
            ++ok;
        } catch (const std::exception &e) {
            if (++fail < 20) {
                std::cerr << file << " " << e.what() << "\n";
            }
        }
    }
    std::cout << ok << " modules, " << fail << " failures\n";
    return fail || !ok;
}

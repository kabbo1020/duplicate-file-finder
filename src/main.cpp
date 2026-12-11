// duplicate-file-finder: find identical files in a folder tree.
// Read-only: it never deletes or modifies anything.
#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

namespace fs = std::filesystem;

static void printUsage() {
    std::cout
        << "Usage: duplicate-file-finder <folder> [--min-size BYTES] [--json]\n\n"
        << "Scans <folder> recursively and reports groups of identical files.\n"
        << "Files are grouped by size first, then compared byte for byte,\n"
        << "so reported duplicates are exact copies. Nothing is deleted.\n\n"
        << "Options:\n"
        << "  --min-size BYTES  Ignore files smaller than BYTES (default: 1)\n"
        << "  --json            Print the report as JSON\n"
        << "  --help            Show this help\n";
}

// FNV-1a 64-bit hash of a file's contents; used only to bucket
// same-size files before the exact byte comparison.
static bool hashFile(const fs::path& path, std::uint64_t& out) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return false;
    std::uint64_t h = 1469598103934665603ULL;
    char buf[65536];
    while (in) {
        in.read(buf, sizeof(buf));
        std::streamsize n = in.gcount();
        for (std::streamsize i = 0; i < n; ++i) {
            h ^= static_cast<unsigned char>(buf[i]);
            h *= 1099511628211ULL;
        }
    }
    out = h;
    return true;
}

static bool sameContent(const fs::path& a, const fs::path& b) {
    std::ifstream fa(a, std::ios::binary), fb(b, std::ios::binary);
    if (!fa || !fb) return false;
    char ba[65536], bb[65536];
    while (true) {
        fa.read(ba, sizeof(ba));
        fb.read(bb, sizeof(bb));
        std::streamsize na = fa.gcount(), nb = fb.gcount();
        if (na != nb) return false;
        if (na == 0) return true;
        if (!std::equal(ba, ba + na, bb)) return false;
    }
}

static std::string jsonEscape(const std::string& s) {
    std::string out;
    for (char c : s) {
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (static_cast<unsigned char>(c) < 0x20) {
                    const char* hex = "0123456789abcdef";
                    out += "\\u00";
                    out += hex[(c >> 4) & 0xf];
                    out += hex[c & 0xf];
                } else {
                    out += c;
                }
        }
    }
    return out;
}

struct Group {
    std::uintmax_t size;
    std::vector<fs::path> files;
};

int main(int argc, char** argv) {
    fs::path root;
    std::uintmax_t minSize = 1;
    bool json = false;

    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "--help" || arg == "-h") {
            printUsage();
            return 0;
        } else if (arg == "--json") {
            json = true;
        } else if (arg == "--min-size") {
            if (i + 1 >= argc) {
                std::cerr << "error: --min-size needs a value\n";
                return 2;
            }
            try {
                minSize = std::stoull(argv[++i]);
            } catch (...) {
                std::cerr << "error: --min-size must be a number of bytes\n";
                return 2;
            }
        } else if (!arg.empty() && arg[0] == '-') {
            std::cerr << "error: unknown option " << arg << "\n";
            return 2;
        } else if (root.empty()) {
            root = arg;
        } else {
            std::cerr << "error: only one folder can be scanned\n";
            return 2;
        }
    }

    if (root.empty()) {
        printUsage();
        return 2;
    }
    std::error_code ec;
    if (!fs::is_directory(root, ec)) {
        std::cerr << "error: not a folder: " << root.string() << "\n";
        return 2;
    }

    // Collect regular files (symlinks are skipped to avoid double-counting).
    std::map<std::uintmax_t, std::vector<fs::path>> bySize;
    std::uintmax_t scanned = 0, skipped = 0;
    for (auto it = fs::recursive_directory_iterator(
             root, fs::directory_options::skip_permission_denied, ec);
         it != fs::recursive_directory_iterator(); it.increment(ec)) {
        if (ec) { ec.clear(); continue; }
        const auto& entry = *it;
        std::error_code ec2;
        if (!entry.is_regular_file(ec2) || entry.is_symlink(ec2)) continue;
        auto size = entry.file_size(ec2);
        if (ec2) { ++skipped; continue; }
        if (size < minSize) continue;
        bySize[size].push_back(entry.path());
        ++scanned;
    }

    std::vector<Group> groups;
    for (auto& [size, paths] : bySize) {
        if (paths.size() < 2) continue;
        std::sort(paths.begin(), paths.end());
        std::map<std::uint64_t, std::vector<fs::path>> byHash;
        for (const auto& p : paths) {
            std::uint64_t h;
            if (hashFile(p, h)) byHash[h].push_back(p);
            else ++skipped;
        }
        for (auto& [h, bucket] : byHash) {
            if (bucket.size() < 2) continue;
            // Split the hash bucket by exact content.
            std::vector<std::vector<fs::path>> exact;
            for (const auto& p : bucket) {
                bool placed = false;
                for (auto& g : exact) {
                    if (sameContent(g.front(), p)) {
                        g.push_back(p);
                        placed = true;
                        break;
                    }
                }
                if (!placed) exact.push_back({p});
            }
            for (auto& g : exact) {
                if (g.size() >= 2) groups.push_back({size, std::move(g)});
            }
        }
    }

    std::sort(groups.begin(), groups.end(), [](const Group& a, const Group& b) {
        auto wasteA = a.size * (a.files.size() - 1);
        auto wasteB = b.size * (b.files.size() - 1);
        if (wasteA != wasteB) return wasteA > wasteB;
        return a.files.front() < b.files.front();
    });

    std::uintmax_t wasted = 0, dupFiles = 0;
    for (const auto& g : groups) {
        wasted += g.size * (g.files.size() - 1);
        dupFiles += g.files.size() - 1;
    }

    if (json) {
        std::cout << "{\n  \"scanned\": " << scanned
                  << ",\n  \"skipped\": " << skipped
                  << ",\n  \"duplicateGroups\": " << groups.size()
                  << ",\n  \"extraCopies\": " << dupFiles
                  << ",\n  \"wastedBytes\": " << wasted
                  << ",\n  \"groups\": [";
        bool firstGroup = true;
        for (const auto& g : groups) {
            std::cout << (firstGroup ? "\n" : ",\n");
            firstGroup = false;
            std::cout << "    {\"sizeBytes\": " << g.size << ", \"files\": [";
            bool firstFile = true;
            for (const auto& p : g.files) {
                std::cout << (firstFile ? "" : ", ");
                firstFile = false;
                std::cout << '"' << jsonEscape(p.string()) << '"';
            }
            std::cout << "]}";
        }
        std::cout << (groups.empty() ? "]\n}\n" : "\n  ]\n}\n");
    } else {
        std::cout << "Scanned " << scanned << " file(s)";
        if (skipped) std::cout << ", skipped " << skipped << " unreadable";
        std::cout << ".\n";
        if (groups.empty()) {
            std::cout << "No duplicate files found.\n";
        } else {
            for (const auto& g : groups) {
                std::cout << "\n" << g.files.size() << " copies, " << g.size
                          << " bytes each (" << g.size * (g.files.size() - 1)
                          << " bytes wasted):\n";
                for (const auto& p : g.files) std::cout << "  " << p.string() << "\n";
            }
            std::cout << "\nTotal: " << groups.size() << " group(s), " << dupFiles
                      << " extra copy/copies, " << wasted << " bytes wasted.\n"
                      << "Nothing was deleted. Review the list and remove copies yourself.\n";
        }
    }
    return 0;
}

#include "compiler.hpp"

#include <algorithm>

#include "project.hpp" // writeFileAtomic

namespace fs = std::filesystem;

namespace p2e {
namespace {

std::string utf8(const fs::path& p)
{
    const auto u = p.generic_u8string();
    return {u.begin(), u.end()};
}

} // namespace

Compilation prepareCompile(const Machine& m, const fs::path& build, const std::vector<SourceTree>& trees,
                           std::vector<std::string> sources, const std::vector<std::string>& options, const std::string& name,
                           bool library)
{
    fs::create_directories(build);
    const bool all = sources.empty();
    if (all)
        for (const auto& entry : fs::directory_iterator(build))
            if (entry.is_regular_file() && entry.path().extension() == ".c") sources.push_back(utf8(entry.path().filename()));
    for (const SourceTree& tree : trees) {
        const fs::path to = build / tree.as;
        fs::remove_all(to); // drop files that no longer exist
        if (!fs::is_directory(tree.folder)) continue;
        for (const auto& entry : fs::recursive_directory_iterator(tree.folder)) {
            const fs::path extension = entry.path().extension();
            if (!entry.is_regular_file() || (extension != ".c" && extension != ".h")) continue;
            const fs::path relative = entry.path().lexically_relative(tree.folder);
            fs::create_directories((to / relative).parent_path());
            fs::copy_file(entry.path(), to / relative);
            if (all && extension == ".c") sources.push_back(tree.as + "/" + utf8(relative));
        }
    }
    std::sort(sources.begin(), sources.end());

    const bool windows = m.os == Machine::Os::Windows;
    const char* suffix = !library ? (windows ? ".exe" : "") : windows ? ".dll" : m.os == Machine::Os::Mac ? ".dylib" : ".so";
    Compilation out;
    out.folder = build;
    out.output = build / (name + suffix);
    std::error_code ec;
    fs::remove(out.output, ec);

    const fs::path compiler = findProgram(m, Dependency::Compiler);
    if (compiler.empty()) return out;
    const auto u8 = compiler.u8string();
    out.args = {std::string(u8.begin(), u8.end())};
    // TinyCC on Linux does not know where it was unpacked; on Windows it does, and
    // is not told, since the path may be one it could not read from an argument.
    if (m.os == Machine::Os::Linux && compiler.parent_path() == m.bundled) out.args.push_back("-B" + utf8(m.bundled));
    out.args.push_back("-Wall");
    if (library) {
        out.args.push_back("-shared");
        if (!windows) out.args.push_back("-fPIC");
    }
    out.args.insert(out.args.end(), options.begin(), options.end());
    out.args.push_back("-o");
    out.args.push_back(name + suffix);
    out.args.insert(out.args.end(), sources.begin(), sources.end());
    if (!windows) out.args.push_back("-lm");
    return out;
}

Compilation prepareScripts(const Machine& m, const fs::path& project, const fs::path& common, const fs::path& build)
{
    fs::create_directories(build);
    writeFileAtomic(build / "abi.c",
                    "#include \"p2e/game.h\"\n"
                    "P2E_EXPORT unsigned p2e_script_abi(void)\n{\n"
                    "    return (unsigned)(sizeof(P2eWorld) * 31u + sizeof(P2eScript) * 7u + sizeof(P2eGame) + P2E_FORMAT_VERSION * 100000u);\n"
                    "}\n");
    return prepareCompile(m, build, {{common, "common"}, {project / "scripts", "scripts"}}, {},
                          {"-Icommon/include", "-Iscripts", "-DP2E_SCRIPT_LIBRARY", "-D_CRT_SECURE_NO_WARNINGS"}, "game_scripts",
                          true);
}

} // namespace p2e

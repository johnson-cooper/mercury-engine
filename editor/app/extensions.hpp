// Extensions: folders with an extension.json that adds menu commands, asset
// importers and after-export steps. Each is a separate program, run without a
// shell, and only after the user has enabled that exact set of files.
// docs/EXTENSIONS.md describes the format. No UI and no processes here.
#pragma once

#include <filesystem>
#include <map>
#include <string>
#include <vector>

namespace p2e {

constexpr int kExtensionApi = 1;

struct ExtensionCommand {
    std::string title;
    std::vector<std::string> run; // program, then its arguments
};

struct ExtensionImporter {
    std::vector<std::string> extensions; // lower case, with the dot
    std::string produces;                // the asset type it writes, ".tga"
    std::vector<std::string> run;
};

struct Extension {
    std::filesystem::path folder;
    std::string name, version, description;
    std::vector<ExtensionCommand> commands;
    std::vector<ExtensionImporter> importers;
    std::vector<std::vector<std::string>> afterExport;
    std::string hash;    // SHA-256 over every file in the folder
    std::string problem; // why it cannot be used; empty when fine
    bool enabled = false;
};

// Reads one folder. Never throws: what is wrong is in `problem`.
Extension loadExtension(const std::filesystem::path& folder);
// Those in <projectRoot>/extensions and <settings>/extensions, with `enabled`
// set for the ones the user approved as they are now. Either path may be empty.
std::vector<Extension> findExtensions(const std::filesystem::path& projectRoot, const std::filesystem::path& settings);
// Records or removes the user's approval in <settings>. Throws on failure.
void enableExtension(Extension& extension, const std::filesystem::path& settings, bool enable);
// Whether the files are still the ones that were read.
bool unchanged(const Extension& extension);

// Fills {extension}, {project}, {scene}, {entity}, {input}, {output} and
// {python} from `values`. Throws for a program that must not be run (a batch file).
std::vector<std::string> expandCommand(const std::vector<std::string>& run, const std::map<std::string, std::string>& values);

std::string sha256(const std::string& bytes); // hex

} // namespace p2e

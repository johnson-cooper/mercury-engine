#include "staging.hpp"

#include <algorithm>
#include <cctype>
#include <stdexcept>
#include <string_view>

#include "project.hpp"

namespace p2e {
namespace {

std::size_t need(const std::string& yaml, std::string_view text, std::size_t from = 0)
{
    const std::size_t at = yaml.find(text, from);
    if (at == std::string::npos)
        throw std::runtime_error("staged.yaml has no \"" + std::string(text) + "\"; the runtime does not match this editor.");
    return at;
}

void replace(std::string& yaml, std::string_view text, std::string_view with)
{
    yaml.replace(need(yaml, text), text.size(), with);
}

} // namespace

bool networkRace(const Project& project)
{
    const Scene scene = loadScene(project);
    unsigned cars = 0;
    for (const Entity& entity : scene.entities) {
        if (!entity.vehicle) continue;
        if (entity.vehicle->driver != Driver::Script) return false;
        ++cars;
    }
    return cars >= 2;
}

std::string stagedBuildFile(std::string yaml, unsigned features, bool race)
{
    features = resolveFeatures(features);
    const auto has = [&](Feature f) { return (features & f) != 0; };
    yaml.erase(std::remove(yaml.begin(), yaml.end(), '\r'), yaml.end()); // a Windows checkout

    // Every switch is stated, so nothing depends on the defaults in the source.
    std::string defines;
    for (const FeatureInfo& f : kFeatures) {
        std::string key = "P2E_MMCE";
        if (f.bit != kFeatureMmce) {
            key = "P2E_FEATURE_";
            for (const char* c = f.name; *c; ++c)
                key += *c == '-' ? '_' : static_cast<char>(std::toupper(static_cast<unsigned char>(*c)));
        }
        defines += (defines.empty() ? "" : ", ") + key + (has(f.bit) ? "=1" : "=0");
    }
    race = race && has(kFeatureNetwork) && has(kFeature3D) && has(kFeatureVehicles);
    defines += std::string(", P2E_NET_RACE=") + (race ? "1" : "0");
    replace(yaml, "    debug: true\n", "    debug: true\n    defines: [" + defines + "]\n");

    std::string modules = has(kFeatureAudio) ? "libsd, p2audio, " : "";
    modules += "p2probe, iomanx, bdm, bdmfs_fatfs, usbd, usbmass_bd";
    if (has(kFeatureMmce)) {
        modules += ", sio2man, padman";
        if (has(kFeatureSave)) modules += ", mcman, mcserv";
        modules += ", mmceman";
    }
    if (has(kFeatureNetwork)) modules += ", dev9, netman, smap";
    const std::string_view embed = "embed_irx: [";
    const std::size_t list = need(yaml, embed) + embed.size();
    yaml.replace(list, need(yaml, "]", list) - list, modules);

    // The client, its protocol and EE lwIP. Off, none of it is compiled or linked.
    if (has(kFeatureNetwork)) {
        // The party game's client always; the arena's, which is first person, with 3D; or, for a project
        // whose startup scene is a race, the race's in place of the arena's.
        std::string sources = "scripts/*.c, ps2/net/*.c, net/src/codec.c, net/src/window.c, net/src/session.c, "
                              "net/src/netgame.c, net/src/netparty.c, net/src/netplay.c, net/src/netconfig.c, net/src/netmatch.c";
        if (race) sources += ", net/src/netrace.c";
        else if (has(kFeature3D))
            sources += ", net/src/netarena.c, net/src/predict.c, net/src/interpolate.c, net/src/lagcomp.c";
        replace(yaml, "scripts/*.c]", sources + "]");
        replace(yaml, "include_dirs: [common/include]", "include_dirs: [common/include, net/include]");
        replace(yaml, "libs: [", "libs: [ps2ip, netman, ");
    }
    if (!has(kFeature3D)) replace(yaml, "ps2/ee/*.vcl, ", "");
    if (!has(kFeatureSave)) replace(yaml, "pad, mc, ", "pad, ");

    const std::string_view audio = "  - name: p2audio\n";
    const std::size_t target = need(yaml, audio);
    if (!has(kFeatureAudio)) {
        const std::size_t next = yaml.find("\n  - name:", target + audio.size());
        yaml.erase(target, next == std::string::npos ? std::string::npos : next + 1 - target);
        return yaml;
    }
    const bool stream = has(kFeatureMusicStream);
    if (!stream) {
        replace(yaml, ", ps2/iop/stream.c", "");
        replace(yaml, ", ioman, sysclib", "");
    }
    replace(yaml, audio, std::string(audio) + "    defines: [P2E_FEATURE_MUSIC_STREAM=" + (stream ? "1" : "0") + "]\n");
    return yaml;
}

} // namespace p2e

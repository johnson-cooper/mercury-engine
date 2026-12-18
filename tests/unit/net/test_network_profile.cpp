#include <algorithm>
#include <stdexcept>
#include <string_view>

#include "../support/check.hpp"
#include "server_export.hpp"

namespace fs = std::filesystem;
using namespace p2e;

namespace {

bool refused(const Project& project, const Scene& scene)
{
    try {
        (void)networkProfile(project, scene);
        return false;
    } catch (const std::runtime_error& error) {
        const std::string_view message(error.what());
        return message.find("no network game") != message.npos ||
               message.find("no supported network game") != message.npos;
    }
}

} // namespace

int main()
{
    const auto root = fs::temp_directory_path() / ("p2e-network-profile-" + idToString(newId()));
    Project project = createRacingProject(root, "Sunspur Circuit");
    Scene startup = loadScene(project);
    CHECK(refused(project, startup));
    project.features |= kFeatureNetwork;
    const NetworkProfile linked = networkProfile(project, startup);
    CHECK(linked.game == NetworkGame::Racing);
    CHECK(std::string_view(linked.server) == "netplay_racing_server");
    CHECK(std::string_view(linked.client) == "netplay_racing_desktop");
    CHECK(linked.seats == 4);

    // An online scene left on disk is not part of the pack without a link.
    std::erase_if(startup.entities, [](const Entity& entity) {
        return entity.trigger && !entity.trigger->scene.empty();
    });
    CHECK(refused(project, startup));

    project.startupScene = "scenes/online.p2scene";
    Scene online = loadScene(project);
    CHECK(networkProfile(project, online).seats == 4);
    std::erase_if(online.entities, [](const Entity& entity) { return entity.trackPoint.has_value(); });
    CHECK(refused(project, online));

    fs::remove_all(root);
    return checkResult();
}

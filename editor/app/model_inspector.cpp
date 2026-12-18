#include "editor.hpp"

#include <algorithm>
#include <cmath>
#include <system_error>

#include <imgui.h>

#include "model_warnings.hpp"

namespace p2e {
namespace {

template <class T>
const T* section(const P2eWorld& world, int kind)
{
    return reinterpret_cast<const T*>(reinterpret_cast<const unsigned char*>(world.scene) + world.scene->section[kind].offset);
}

const P2eSkinInstance* skinInstance(const P2eWorld& world, Id entity)
{
    const auto index = p2e_pak_entity_index(world.pak, world.scene_entry, entity);
    const auto* skins = section<P2eSkinInstance>(world, P2E_SEC_SKIN);
    const auto end = skins + world.scene->section[P2E_SEC_SKIN].count;
    const auto found = std::find_if(skins, end, [index](const auto& skin) { return skin.entity == index; });
    return found == end ? nullptr : found;
}

bool inspectFile(const std::filesystem::path& file, std::size_t limit)
{
    std::error_code error;
    const auto bytes = std::filesystem::file_size(file, error);
    return !error && bytes <= limit;
}

} // namespace

void Editor::updateModelWarnings()
{
    modelWarnings.clear();
    std::map<Id, std::set<std::string>> assigned;
    const auto sceneUsed = [&](const Scene& scene) {
        for (const auto& entity : scene.entities)
            if (entity.skin && entity.mesh) assigned[entity.mesh->mesh].insert(entity.skin->clip);
    };
    sceneUsed(doc.scene);
    bool complete = true;
    std::vector<std::string> scriptsText;
    try {
        const auto paths = doc.project.sceneFiles();
        complete = paths.size() <= P2E_MAX_ASSETS;
        for (const auto& path : paths) {
            if (!complete) break;
            if (path == doc.scenePath) continue;
            complete = inspectFile(doc.project.root / path, P2E_MAX_PAK_BYTES);
            if (complete) sceneUsed(loadScene(doc.project, path));
        }
        const auto folder = doc.project.root / "scripts";
        if (std::filesystem::exists(folder)) {
            std::size_t bytes = 0;
            std::size_t entries = 0;
            for (const auto& entry : std::filesystem::recursive_directory_iterator(folder)) {
                if (++entries > P2E_MAX_ASSETS || !complete) {
                    complete = false;
                    break;
                }
                const auto ext = entry.path().extension();
                if (!entry.is_regular_file() || (ext != ".c" && ext != ".h")) continue;
                if (entry.file_size() > P2E_MAX_PAK_BYTES - bytes) {
                    complete = false;
                    break;
                }
                auto source = readFile(entry.path());
                bytes += source.size();
                if (bytes > P2E_MAX_PAK_BYTES) {
                    complete = false;
                    break;
                }
                scriptsText.push_back(std::move(source));
            }
        }
    } catch (const std::exception&) {
        complete = false;
    }

    std::size_t inspected = 0;
    for (const auto& asset : doc.project.assets) {
        if (asset.type != AssetType::Mesh || asset.path.empty()) continue;
        if (++inspected > P2E_MAX_ASSETS) break;
        const auto& info = skinInfo(asset.id);
        const auto warn = [&](std::string text) {
            if (modelWarnings.size() < P2E_MAX_ASSETS)
                modelWarnings.push_back({Severity::Warning, asset.name + ": " + text, {}, 0, asset.id});
        };
        for (const auto& material : info.materials)
            for (auto& text : materialWarnings(material)) warn(std::move(text));
        if (const auto text = boneWarning(info.jointCount); !text.empty()) warn(text);
        if (!complete) continue;
        const auto assignedClips = assigned.find(asset.id);
        const std::set<std::string> none;
        const auto& clips = assignedClips == assigned.end() ? none : assignedClips->second;
        for (std::size_t i = 0; i < info.clips.size(); ++i) {
            const auto& clip = info.clips[i];
            if (!clipReferenced(clip, i == 0, clips, scriptsText))
                warn("No authored entity or literal script reference found for clip " + clip + ".");
        }
    }
}

void Editor::inspectModel(Id mesh, const Entity* entity)
{
    const Asset* asset = doc.project.findAsset(mesh);
    if (!asset || asset->type != AssetType::Mesh || asset->path.empty()) return;
    const SkinInfo& info = skinInfo(mesh);
    const auto* world = preview.world();
    const bool hasWorld = world && world->scene_entry == 0 && cookedRevision == doc.revision();
    const P2eSkinInstance* instance = hasWorld && entity && entity->skin ? skinInstance(*world, entity->id) : nullptr;

    ImGui::PushID(asset->path.c_str());
    if (ImGui::CollapsingHeader("Model materials", ImGuiTreeNodeFlags_DefaultOpen)) {
        ImGui::TextUnformatted(asset->name.c_str());
        if (!info.materialProblem.empty()) ImGui::TextWrapped("%s", info.materialProblem.c_str());
        else if (info.materials.empty()) ImGui::TextDisabled("No glTF materials.");
        for (const auto& m : info.materials) {
            ImGui::PushID(&m);
            if (ImGui::TreeNodeEx(m.name.c_str(), ImGuiTreeNodeFlags_DefaultOpen)) {
                ImGui::ColorButton("##base", ImVec4(m.color[0], m.color[1], m.color[2], m.color[3]));
                ImGui::SameLine();
                ImGui::Text("Base %.2f %.2f %.2f %.2f", m.color[0], m.color[1], m.color[2], m.color[3]);
                ImGui::TextWrapped("%s%s", m.image.empty() ? "No base image" : m.image.c_str(), m.shared ? " (shared)" : "");
                ImGui::Text("Vertex colours: %s", m.vertexColors ? "yes" : "no");
                ImGui::TreePop();
            }
            ImGui::PopID();
        }
        Id texture = mesh; // the model's atlas has the model asset ID
        bool known = false;
        if (hasWorld && entity) {
            const auto index = p2e_pak_entity_index(world->pak, world->scene_entry, entity->id);
            const auto* meshes = section<P2eMeshInstance>(*world, P2E_SEC_MESH);
            for (std::uint32_t i = 0; i < world->scene->section[P2E_SEC_MESH].count; ++i) {
                if (meshes[i].entity != index) continue;
                known = true;
                texture = meshes[i].texture == P2E_NONE ? 0 : world->pak->entries[meshes[i].texture].asset_id;
                break;
            }
        }
        if (budget && texture) {
            const auto found = std::find_if(budget->textures.begin(), budget->textures.end(),
                                            [texture](const TextureUse& use) { return use.id == texture; });
            if (found != budget->textures.end())
                ImGui::TextWrapped("PS2: 1 cooked image, %zu GS bytes + %zu palette blocks (256 bytes each).",
                                   found->gsBytes, found->clutBlocks);
            else ImGui::TextDisabled("Cooked texture cost unavailable.");
        } else if (known && !texture) ImGui::TextDisabled("PS2: 0 images, 0 GS bytes.");
    }

    if (info.skinned && ImGui::CollapsingHeader("Animation clips", ImGuiTreeNodeFlags_DefaultOpen)) {
        ImGui::Text("%zu bones (limit %u)", info.jointCount, P2E_MAX_JOINTS);
        if (!info.problem.empty()) ImGui::TextWrapped("%s", info.problem.c_str());
        if (instance) {
            const auto* skin = static_cast<const P2eSkinHeader*>(p2e_pak_blob(world->pak, instance->skin));
            ImGui::TextWrapped("%u skinned vertices per frame (scene limit %u).", skin->vertex_count, P2E_MAX_SKINNED_VERTICES);
        }
        for (std::size_t i = 0; i < info.frames.size(); ++i) {
            ImGui::PushID(static_cast<int>(i));
            ImGui::TextWrapped("%s: %.2f s, %u frames", info.clips[i].c_str(), info.lengths[i], info.frames[i]);
            if (instance && !playing && !gameView) {
                const bool current = clipPreview.active && clipPreview.entity == entity->id && clipPreview.clip == i;
                if (ImGui::SmallButton(current && clipPreview.playing ? "Pause" : "Preview")) {
                    if (current) clipPreview.playing = !clipPreview.playing;
                    else clipPreview = {entity->id, static_cast<std::uint32_t>(i), 0, true, true};
                }
                if (current) {
                    ImGui::SameLine();
                    if (ImGui::SmallButton("Stop")) clipPreview = {};
                    if (ImGui::SliderFloat("Time", &clipPreview.time, 0.0f, info.lengths[i], "%.2f s"))
                        clipPreview.playing = false;
                }
                ImGui::SameLine();
                ImGui::TextDisabled("%s", entity->skin->loop ? "Loops" : "Once");
            }
            ImGui::PopID();
        }
    }
    for (const auto& warning : modelWarnings)
        if (warning.asset == mesh) ImGui::TextWrapped("%s", warning.text.c_str());
    ImGui::PopID();
}

bool Editor::renderClipPreview(float dt, P2eWorld& view, P2eSkinState* states, std::uint8_t* skinOf)
{
    auto* world = preview.mutableWorld();
    if (!clipPreview.active || clipPreview.entity != selected || !world || world->scene_entry != 0) {
        clipPreview = {};
        return false;
    }
    const auto* instance = skinInstance(*world, selected);
    if (!instance) return false;
    const auto* data = p2e_pak_blob(world->pak, instance->skin);
    const auto* header = static_cast<const P2eSkinHeader*>(data);
    if (clipPreview.clip >= header->clip_count) return false;
    const auto slot = instance - section<P2eSkinInstance>(*world, P2E_SEC_SKIN);
    view = *world;
    view.skins = states;
    view.skin_of = skinOf;
    const auto count = world->scene->section[P2E_SEC_MESH].count;
    for (std::uint32_t i = 0; i < count; ++i)
        skinOf[i] = world->skin_of[i] == slot + 1 ? world->skin_of[i] : 0;
    P2eSkinState& state = states[slot];
    p2e_skin_start(&state, instance);
    state.clip = clipPreview.clip;
    state.time = clipPreview.time;
    if (clipPreview.playing) {
        state.flags = (state.flags & ~P2E_SKIN_FRESH) | P2E_SKIN_PLAYING;
        p2e_skin_step(data, &state, std::clamp(dt, 0.0f, 0.1f));
        clipPreview.time = state.time;
    }
    return true;
}

} // namespace p2e

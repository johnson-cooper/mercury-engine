#include "editor.hpp"

#include <imgui.h>
#include <imgui_stdlib.h>
#include <nlohmann/json.hpp>

namespace p2e {
namespace {
using Json = nlohmann::ordered_json;

template<class Edit>
void edit(std::string& error, Edit action)
{
    try {
        action();
        error.clear();
    } catch (const std::exception& e) {
        error = e.what();
    }
}

std::string labelFor(const std::string& field)
{
    if (field == "id") return "Stable ID";
    if (field == "max_count") return "Max count";
    if (field == "next") return "Next node";
    if (field == "target") return "Target ID or variable index";
    std::string label = field;
    if (!label.empty() && label[0] >= 'a' && label[0] <= 'z') label[0] -= 'a' - 'A';
    return label;
}

Json node()
{
    return {{"speaker", ""}, {"text", ""}, {"effects", Json::array()}, {"choices", Json::array()}, {"next", nullptr}};
}

Json newRecord(const std::string& field)
{
    if (field == "nodes") return node();
    if (field == "choices") return {{"text", ""}, {"conditions", Json::array()}, {"effects", Json::array()}, {"next", nullptr}};
    if (field == "stages") return "";
    if (field == "effects") return {{"kind", "set_var"}, {"target", 0}, {"value", 0}};
    if (field == "conditions") return {{"kind", "var_equal"}, {"target", 0}, {"value", 0}};
    const auto id = idToString(newId());
    const std::string suffix = id.substr(8);
    if (field == "items") return {{"id", id}, {"name", "item_" + suffix}, {"title", "New item"},
                                  {"description", ""}, {"max_count", 1}, {"slot", "none"}};
    if (field == "quests") return {{"id", id}, {"name", "quest_" + suffix}, {"title", "New quest"}, {"stages", Json::array({""})}};
    return {{"id", id}, {"name", "dialogue_" + suffix}, {"nodes", Json::array({node()})}};
}

std::string heading(const Json& entry, const std::string& field, std::size_t index)
{
    if (entry.is_object()) {
        for (const char* name : {"title", "name", "text", "kind"}) {
            const auto value = entry.find(name);
            if (value != entry.end() && value->is_string()) {
                const auto& text = value->get_ref<const std::string&>();
                if (!text.empty()) return text.substr(0, text.find('\n'));
            }
        }
    }
    if (field == "nodes") return "Node " + std::to_string(index);
    if (field == "stages") return "Stage " + std::to_string(index + 1);
    return "Record " + std::to_string(index + 1);
}

void showRecord(GameDataDocument& doc, const Json& entry, const std::string& path,
                const std::string& diagnostic, const std::string& field, std::string& error);

void showArray(GameDataDocument& doc, const Json& entries, const std::string& path,
               const std::string& diagnostic, const std::string& field, std::string& error)
{
    ImGui::PushID(path.c_str());
    if (ImGui::SmallButton(("Add " + (field == "choices" ? std::string("choice") : field.substr(0, field.size() - 1))).c_str()))
        edit(error, [&] { doc.append(path, newRecord(field).dump()); });
    for (std::size_t i = 0; i < entries.size(); ++i) {
        const auto& entry = entries[i];
        const std::string index = std::to_string(i);
        const std::string location = diagnostic + field + "[" + index + "]";
        const bool problem = doc.diagnostic().starts_with("data/game.p2data: " + location + ":");
        const std::string title = heading(entry, field, i) + "###record" + index;
        if (problem) ImGui::SetNextItemOpen(true, ImGuiCond_Appearing);
        ImGui::PushID(index.c_str());
        const bool opened = ImGui::TreeNodeEx(title.c_str(), ImGuiTreeNodeFlags_SpanLabelWidth |
                                             (i == 0 ? ImGuiTreeNodeFlags_DefaultOpen : 0));
        if (opened) {
            ImGui::BeginDisabled(i == 0);
            if (ImGui::SmallButton("Move up")) edit(error, [&] { doc.move(path, i, i - 1); });
            ImGui::EndDisabled();
            ImGui::SameLine();
            ImGui::BeginDisabled(i + 1 == entries.size());
            if (ImGui::SmallButton("Move down")) edit(error, [&] { doc.move(path, i, i + 1); });
            ImGui::EndDisabled();
            ImGui::SameLine();
            if (ImGui::SmallButton("Remove")) edit(error, [&] { doc.remove(path, i); });
            else showRecord(doc, entry, path + "/" + index, location + ": ", field, error);
            if (problem) ImGui::TextWrapped("%s", doc.diagnostic().c_str());
            ImGui::TreePop();
        }
        ImGui::PopID();
    }
    ImGui::PopID();
}

void showRecord(GameDataDocument& doc, const Json& entry, const std::string& path,
                const std::string& diagnostic, const std::string& field, std::string& error)
{
    if (entry.is_object()) {
        ImGui::PushID(path.c_str());
        for (auto it = entry.begin(); it != entry.end(); ++it) {
            // These identifiers stay fixed once created. The numeric spelling
            // accepted by the cooker is still visible in authored projects.
            if (it.key() == "id") {
                ImGui::TextDisabled("Stable ID  %s", it->dump().c_str());
            } else if (it->is_array()) {
                if (ImGui::TreeNodeEx(it.key().c_str(), ImGuiTreeNodeFlags_DefaultOpen, "%s", labelFor(it.key()).c_str())) {
                    showArray(doc, *it, path + "/" + it.key(), diagnostic, it.key(), error);
                    ImGui::TreePop();
                }
            } else {
                showRecord(doc, *it, path + "/" + it.key(), diagnostic, it.key(), error);
            }
        }
        for (const char* optional : {"choices", "effects", "conditions"}) {
            const bool applies = (field == "nodes" && std::string_view(optional) != "conditions") ||
                                 (field == "choices" && std::string_view(optional) != "choices");
            if (applies && !entry.contains(optional))
                showArray(doc, Json::array(), path + "/" + optional, diagnostic, optional, error);
        }
        if ((field == "nodes" || field == "choices") && !entry.contains("next"))
            showRecord(doc, nullptr, path + "/next", diagnostic, "next", error);
        ImGui::PopID();
        return;
    }

    const auto label = labelFor(field == "stages" ? "journal" : field);
    ImGui::SetNextItemWidth(-ImGui::GetFontSize() * 13);
    if (field == "slot" && entry.is_string()) {
        const auto current = entry.get<std::string>();
        if (ImGui::BeginCombo(label.c_str(), current.c_str())) {
            for (const char* slot : {"none", "weapon", "armor", "accessory"})
                if (ImGui::Selectable(slot, current == slot)) edit(error, [&] { doc.replace(path, Json(slot).dump()); });
            ImGui::EndCombo();
        }
    } else if (field == "next" || field == "value" || field == "max_count" || field == "target") {
        const bool text = field == "target" && entry.is_string();
        auto value = text ? entry.get<std::string>() : entry.dump();
        if (ImGui::InputText(label.c_str(), &value, ImGuiInputTextFlags_EnterReturnsTrue)) {
            if (field == "target") {
                const auto parsed = Json::parse(value, nullptr, false);
                edit(error, [&] { doc.replace(path, value.size() == 16 || !parsed.is_number_integer() ? Json(value).dump() : value); });
            } else {
                edit(error, [&] { doc.replace(path, value.empty() && field == "next" ? "null" : value); });
            }
        }
    } else if (entry.is_string()) {
        auto value = entry.get<std::string>();
        if (ImGui::InputText(label.c_str(), &value, ImGuiInputTextFlags_EnterReturnsTrue))
            edit(error, [&] { doc.replace(path, Json(value).dump()); });
    }
}
}

void gameDataWindow(Editor& editor)
{
    if (!editor.showGameData) return;
    auto& doc = editor.doc.gameData;
    auto& error = editor.gameDataEditError;
    ImGui::SetNextWindowSize(ImVec2(620, 515), ImGuiCond_FirstUseEver);
    if (ImGui::Begin("Game data", &editor.showGameData, ImGuiWindowFlags_NoDocking)) {
        ImGui::BeginDisabled(!doc.dirty() || !doc.diagnostic().empty());
        if (ImGui::Button("Save data")) editor.save();
        ImGui::EndDisabled();
        ImGui::SameLine();
        ImGui::BeginDisabled(!doc.canUndo());
        if (ImGui::Button("Undo")) doc.undo();
        ImGui::EndDisabled();
        ImGui::SameLine();
        ImGui::BeginDisabled(!doc.canRedo());
        if (ImGui::Button("Redo")) doc.redo();
        ImGui::EndDisabled();
        if (!doc.diagnostic().empty()) ImGui::TextWrapped("%s", doc.diagnostic().c_str());
        if (!error.empty()) ImGui::TextWrapped("%s", error.c_str());
        try {
            const auto root = doc.source().empty() ? Json::object() : Json::parse(doc.source());
            if (!root.is_object()) throw std::runtime_error("Expected a JSON object.");
            if (ImGui::BeginTabBar("Sections")) {
                for (const char* field : {"items", "quests", "dialogues"}) {
                    if (ImGui::BeginTabItem(labelFor(field).c_str())) {
                        const auto entries = root.value(field, Json::array());
                        if (entries.is_array())
                            showArray(doc, entries, std::string("/") + field, "", field, error);
                        else if (ImGui::Button("Replace invalid list"))
                            edit(error, [&] { doc.replace(std::string("/") + field, "[]"); });
                        ImGui::EndTabItem();
                    }
                }
                ImGui::EndTabBar();
            }
        } catch (const std::exception& e) {
            ImGui::TextWrapped("%s", e.what());
            if (ImGui::Button("Start with empty data")) edit(error, [&] { doc.replace("", "{}"); });
        }
    }
    ImGui::End();
}
}

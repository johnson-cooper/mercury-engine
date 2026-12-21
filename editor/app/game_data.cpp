// The game data window: items, quests and dialogues of data/game.p2data (C13).
#include "editor.hpp"

#include <algorithm>

#include <imgui.h>
#include <imgui_internal.h>
#include <imgui_stdlib.h>
#include <nlohmann/json.hpp>

namespace p2e {
namespace {
using Json = nlohmann::ordered_json;

constexpr const char* kConditions[] = {"item_at_least", "stage_equal", "stage_at_least", "var_equal", "var_at_least"};
constexpr const char* kConditionNames[] = {"Holds at least", "Quest stage is", "Quest stage at least",
                                           "Variable is", "Variable at least"};
constexpr const char* kEffects[] = {"give", "take", "set_stage", "set_var", "add_var"};
constexpr const char* kEffectNames[] = {"Give item", "Take item", "Set quest stage", "Set variable", "Add to variable"};

enum class Operand { Item, Quest, Variable };

// What a kind's target refers to.
Operand operandOf(const std::string& kind)
{
    if (kind == "item_at_least" || kind == "give" || kind == "take") return Operand::Item;
    if (kind == "stage_equal" || kind == "stage_at_least" || kind == "set_stage") return Operand::Quest;
    return Operand::Variable;
}

// One window's widgets and the values they act on for this frame.
struct View {
    GameDataDocument& doc;
    const Json& root;
    std::string& error;
    // The text being typed; it becomes one undo step when the field is left.
    std::string& draftPath;
    std::string& draft;

    template<class Edit> void edit(Edit action)
    {
        try {
            action();
            error.clear();
        } catch (const std::exception& e) {
            error = e.what();
        }
    }

    void set(const std::string& path, const Json& value)
    {
        edit([&] { doc.replace(path, value.dump()); });
    }

    void clearDraft()
    {
        draftPath.clear();
        draft.clear();
        if (ImGui::GetCurrentContext()) ImGui::ClearActiveID();
    }

    // A text field that reports a finished edit.
    bool field(const std::string& label, const std::string& path, std::string& value)
    {
        const std::string before = value;
        if (draftPath == path) value = draft;
        ImGui::PushID(path.c_str());
        ImGui::InputText(label.c_str(), &value);
        const bool active = ImGui::IsItemActive();
        ImGui::PopID();
        if (active) {
            draftPath = path;
            draft = value;
            return false;
        }
        if (draftPath != path) return false;
        draftPath.clear();
        return value != before;
    }

    // An integer, or whatever the file holds instead until it is corrected.
    void number(const std::string& label, const std::string& path, const Json& entry)
    {
        std::string value = entry.dump();
        if (!field(label, path, value)) return;
        const Json parsed = Json::parse(value, nullptr, false);
        if (parsed.is_number_integer()) set(path, parsed);
        else error = label + " must be a whole number.";
    }
};

std::uint64_t idOf(const Json& value)
{
    try {
        if (value.is_string()) return idFromString(value.get<std::string>());
        if (value.is_number_unsigned()) return value.get<std::uint64_t>();
    } catch (const std::exception&) {
    }
    return 0;
}

std::string textOf(const Json& entry, const char* key)
{
    if (!entry.is_object()) return {};
    const auto value = entry.find(key);
    if (value == entry.end() || !value->is_string()) return {};
    const auto& text = value->get_ref<const std::string&>();
    return text.substr(0, text.find('\n'));
}

// The record of `list` ("items" or "quests") that `target` refers to.
const Json* recordOf(const Json& root, const char* list, const Json& target)
{
    const auto records = root.find(list);
    const std::uint64_t id = idOf(target);
    if (records == root.end() || !records->is_array() || !id) return nullptr;
    for (const auto& record : *records)
        if (record.is_object() && record.contains("id") && idOf(record["id"]) == id) return &record;
    return nullptr;
}

std::string targetName(const Json& root, Operand operand, const Json& target)
{
    if (operand == Operand::Variable) return "variable " + target.dump();
    const Json* record = recordOf(root, operand == Operand::Item ? "items" : "quests", target);
    return record ? textOf(*record, "name") : "missing " + target.dump();
}

std::string stageName(const Json* quest, int stage)
{
    if (stage == 0) return "Not started";
    if (stage == 255) return "Done";
    std::string name = "Stage " + std::to_string(stage);
    if (quest && quest->contains("stages")) {
        const auto& stages = (*quest)["stages"];
        if (stages.is_array() && stage > 0 && static_cast<std::size_t>(stage) <= stages.size() && stages[stage - 1].is_string())
            name += ": " + stages[stage - 1].get<std::string>();
    }
    return name;
}

std::string labelFor(const std::string& field)
{
    if (field == "max_count") return "Max count";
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

std::string heading(const Json& root, const Json& entry, const std::string& field, std::size_t index)
{
    if ((field == "effects" || field == "conditions") && entry.is_object() && entry.contains("target") &&
        entry.contains("value")) {
        const std::string kind = textOf(entry, "kind");
        const bool condition = field == "conditions";
        for (int i = 0; i < 5; ++i) {
            if (kind != (condition ? kConditions : kEffects)[i]) continue;
            const Operand operand = operandOf(kind);
            const std::string amount = operand == Operand::Quest && entry["value"].is_number_integer()
                                           ? stageName(nullptr, entry["value"].get<int>())
                                           : entry["value"].dump();
            return std::string((condition ? kConditionNames : kEffectNames)[i]) + ": " +
                   targetName(root, operand, entry["target"]) + ", " + amount;
        }
    }
    const std::string number = field == "nodes" ? "Node " + std::to_string(index) + ": " : "";
    for (const char* key : {"title", "name", "text"}) {
        const std::string text = textOf(entry, key);
        if (!text.empty()) return number + text;
    }
    if (field == "stages") return "Stage " + std::to_string(index + 1);
    if (field == "nodes") return "Node " + std::to_string(index);
    return "Record " + std::to_string(index + 1);
}

// Condition or effect: the kind decides what can be picked as target and value.
void showOperation(View& v, const Json& entry, const std::string& path, bool condition)
{
    const char* const* kinds = condition ? kConditions : kEffects;
    const char* const* names = condition ? kConditionNames : kEffectNames;
    const std::string kind = textOf(entry, "kind");
    const int current = static_cast<int>(std::find(kinds, kinds + 5, kind) - kinds);
    if (ImGui::BeginCombo("Kind", current < 5 ? names[current] : kind.c_str())) {
        for (int i = 0; i < 5; ++i) {
            if (!ImGui::Selectable(names[i], i == current) || i == current) continue;
            const Operand operand = operandOf(kinds[i]);
            Json changed = entry;
            changed["kind"] = kinds[i];
            if (current == 5 || operand != operandOf(kind)) {
                const char* list = operand == Operand::Item ? "items" : "quests";
                const auto records = v.root.find(list);
                changed["target"] = 0;
                if (operand != Operand::Variable && records != v.root.end() && records->is_array() && !records->empty() &&
                    records->front().contains("id"))
                    changed["target"] = records->front()["id"];
                changed["value"] = operand == Operand::Variable ? 0 : 1;
            }
            v.set(path, changed);
        }
        ImGui::EndCombo();
    }
    const Operand operand = operandOf(kind);
    const Json target = entry.value("target", Json(0));
    const Json value = entry.value("value", Json(0));
    if (operand == Operand::Variable) {
        const std::string label = "Variable (0.." + std::to_string(P2E_VARS - 1) + ")";
        v.number(label.c_str(), path + "/target", target);
        v.number("Value", path + "/value", value);
        return;
    }
    const char* list = operand == Operand::Item ? "items" : "quests";
    if (ImGui::BeginCombo(operand == Operand::Item ? "Item" : "Quest", targetName(v.root, operand, target).c_str())) {
        const auto records = v.root.find(list);
        if (records != v.root.end() && records->is_array())
            for (const auto& record : *records) {
                if (!record.is_object() || !record.contains("id")) continue;
                ImGui::PushID(record["id"].dump().c_str());
                if (ImGui::Selectable(textOf(record, "name").c_str(), idOf(record["id"]) == idOf(target)))
                    v.set(path + "/target", record["id"]);
                ImGui::PopID();
            }
        ImGui::EndCombo();
    }
    if (operand == Operand::Item) {
        v.number("Count", path + "/value", value);
        return;
    }
    const Json* quest = recordOf(v.root, "quests", target);
    const int stage = value.is_number_integer() ? value.get<int>() : -1;
    if (ImGui::BeginCombo("Stage", stageName(quest, stage).c_str())) {
        const int stages = quest && quest->contains("stages") && (*quest)["stages"].is_array()
                               ? static_cast<int>((*quest)["stages"].size())
                               : 0;
        for (int i = 0; i <= stages + 1; ++i) {
            const int choice = i > stages ? 255 : i;
            ImGui::PushID(i);
            if (ImGui::Selectable(stageName(quest, choice).c_str(), choice == stage)) v.set(path + "/value", choice);
            ImGui::PopID();
        }
        ImGui::EndCombo();
    }
}

// Where a node or choice leads: a node of the same dialogue, or the end.
void showNext(View& v, const Json& entry, const std::string& path)
{
    // path is /dialogues/<n>/nodes/...
    const auto slash = path.find("/nodes/");
    if (slash == std::string::npos) return;
    const Json& nodes = v.root.at(Json::json_pointer(path.substr(0, slash) + "/nodes"));
    const auto name = [&](std::size_t i) { return heading(v.root, nodes[i], "nodes", i); };
    std::string preview = "End";
    if (entry.is_number_unsigned() && entry.get<std::size_t>() < nodes.size()) preview = name(entry.get<std::size_t>());
    else if (!entry.is_null()) preview = "Missing node " + entry.dump();
    if (!ImGui::BeginCombo("Next", preview.c_str())) return;
    if (ImGui::Selectable("End", entry.is_null())) v.set(path, nullptr);
    for (std::size_t i = 0; i < nodes.size(); ++i) {
        ImGui::PushID(static_cast<int>(i));
        if (ImGui::Selectable(name(i).c_str(), entry.is_number_unsigned() && entry.get<std::size_t>() == i))
            v.set(path, i);
        ImGui::PopID();
    }
    ImGui::EndCombo();
}

void showRecord(View& v, const Json& entry, const std::string& path, const std::string& location,
                const std::string& field);

// `location` is the cooker's name for the record holding the list, ending in ": ".
void showArray(View& v, const Json& entries, const std::string& path, const std::string& location, const std::string& field)
{
    ImGui::PushID(path.c_str());
    const std::string one = field == "choices" ? "choice" : field.substr(0, field.size() - 1);
    if (ImGui::SmallButton(("Add " + one).c_str())) {
        v.clearDraft();
        v.edit([&] { v.doc.append(path, newRecord(field).dump()); });
    }
    for (std::size_t i = 0; i < entries.size(); ++i) {
        // An edit above has replaced the document; draw the rest next frame.
        const auto& entry = entries[i];
        const std::string index = std::to_string(i);
        const std::string here = location + field + "[" + index + "]";
        const std::string prefix = "data/game.p2data: " + here + ": ";
        const bool problem = v.doc.diagnostic().starts_with(prefix);
        // Deeper records show their own complaint.
        bool deeper = false;
        if (problem) {
            const std::string rest = v.doc.diagnostic().substr(prefix.size());
            const auto colon = rest.find(": ");
            deeper = colon != std::string::npos && colon > 0 && rest[colon - 1] == ']' && rest.find(' ') == colon + 1;
        }
        const std::string title = heading(v.root, entry, field, i) + "###record" + index;
        if (problem) ImGui::SetNextItemOpen(true, ImGuiCond_Appearing);
        const std::string stableId = entry.is_object() && entry.contains("id") ? entry["id"].dump() : index;
        ImGui::PushID(stableId.c_str());
        const bool opened = ImGui::TreeNodeEx(title.c_str(), ImGuiTreeNodeFlags_SpanLabelWidth |
                                             (i == 0 ? ImGuiTreeNodeFlags_DefaultOpen : 0));
        if (opened) {
            ImGui::BeginDisabled(i == 0);
            if (ImGui::SmallButton("Move up")) {
                v.clearDraft();
                v.edit([&] { v.doc.move(path, i, i - 1); });
            }
            ImGui::EndDisabled();
            ImGui::SameLine();
            ImGui::BeginDisabled(i + 1 == entries.size());
            if (ImGui::SmallButton("Move down")) {
                v.clearDraft();
                v.edit([&] { v.doc.move(path, i, i + 1); });
            }
            ImGui::EndDisabled();
            ImGui::SameLine();
            if (ImGui::SmallButton("Remove")) {
                v.clearDraft();
                v.edit([&] { v.doc.remove(path, i); });
            }
            if (problem && !deeper) ImGui::TextWrapped("%s", v.doc.diagnostic().c_str());
            showRecord(v, entry, path + "/" + index, here + ": ", field);
            ImGui::TreePop();
        }
        ImGui::PopID();
    }
    ImGui::PopID();
}

void showRecord(View& v, const Json& entry, const std::string& path, const std::string& location,
                const std::string& field)
{
    ImGui::PushID(path.c_str());
    ImGui::PushItemWidth(-ImGui::GetFontSize() * 9);
    if (entry.is_object() && (field == "effects" || field == "conditions")) {
        showOperation(v, entry, path, field == "conditions");
    } else if (entry.is_object()) {
        for (auto it = entry.begin(); it != entry.end(); ++it) {
            const std::string child = path + "/" + it.key();
            if (it.key() == "id") {
                // Fixed once created: saves refer to it.
                ImGui::TextDisabled("Stable ID  %s", it->dump().c_str());
            } else if (it.key() == "next") {
                showNext(v, *it, child);
            } else if (it->is_array()) {
                if (ImGui::TreeNodeEx(it.key().c_str(), ImGuiTreeNodeFlags_DefaultOpen, "%s", labelFor(it.key()).c_str())) {
                    showArray(v, *it, child, location, it.key());
                    ImGui::TreePop();
                }
            } else if (it.key() == "slot" && it->is_string()) {
                const auto current = it->get<std::string>();
                if (ImGui::BeginCombo("Slot", current.c_str())) {
                    for (const char* slot : {"none", "weapon", "armor", "accessory"})
                        if (ImGui::Selectable(slot, current == slot)) v.set(child, slot);
                    ImGui::EndCombo();
                }
            } else if (it->is_string()) {
                auto value = it->get<std::string>();
                if (v.field(labelFor(it.key()), child, value)) v.set(child, value);
            } else {
                v.number(labelFor(it.key()), child, *it);
            }
        }
        // Lists and links a hand-written file may leave out.
        for (const char* optional : {"effects", "choices", "conditions"}) {
            const bool applies = (field == "nodes" && std::string_view(optional) != "conditions") ||
                                 (field == "choices" && std::string_view(optional) != "choices");
            if (applies && !entry.contains(optional) &&
                ImGui::TreeNodeEx(optional, ImGuiTreeNodeFlags_DefaultOpen, "%s", labelFor(optional).c_str())) {
                showArray(v, Json::array(), path + "/" + optional, location, optional);
                ImGui::TreePop();
            }
        }
        if ((field == "nodes" || field == "choices") && !entry.contains("next")) showNext(v, nullptr, path + "/next");
    } else if (entry.is_string()) {
        auto value = entry.get<std::string>();
        if (v.field("Journal", path, value)) v.set(path, value);
    }
    ImGui::PopItemWidth();
    ImGui::PopID();
}
}

void gameDataWindow(Editor& editor)
{
    editor.gameDataFocused = false;
    if (!editor.showGameData) return;
    auto& doc = editor.doc.gameData;
    auto& error = editor.gameDataEditError;
    ImGui::SetNextWindowSize(ImVec2(620 * editor.scale, 560 * editor.scale), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_FirstUseEver, ImVec2(0.5f, 0.5f));
    if (ImGui::Begin("Game data", &editor.showGameData, ImGuiWindowFlags_NoDocking)) {
        editor.gameDataFocused = ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows);
        ImGui::BeginDisabled(!doc.dirty());
        if (ImGui::Button("Save data")) editor.save();
        ImGui::EndDisabled();
        ImGui::SameLine();
        ImGui::BeginDisabled(!doc.canUndo());
        if (ImGui::Button("Undo")) {
            editor.gameDataDraftPath.clear();
            editor.gameDataDraft.clear();
            if (ImGui::GetCurrentContext()) ImGui::ClearActiveID();
            doc.undo();
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        ImGui::BeginDisabled(!doc.canRedo());
        if (ImGui::Button("Redo")) {
            editor.gameDataDraftPath.clear();
            editor.gameDataDraft.clear();
            if (ImGui::GetCurrentContext()) ImGui::ClearActiveID();
            doc.redo();
        }
        ImGui::EndDisabled();
        if (!doc.diagnostic().empty()) ImGui::TextWrapped("%s", doc.diagnostic().c_str());
        if (!error.empty()) ImGui::TextWrapped("%s", error.c_str());
        try {
            // A copy: edits replace the document while its old records are drawn.
            const Json root = doc.source().empty() ? Json::object() : Json::parse(doc.source());
            if (!root.is_object()) throw std::runtime_error("Expected a JSON object.");
            View view{doc, root, error, editor.gameDataDraftPath, editor.gameDataDraft};
            if (ImGui::BeginTabBar("Sections")) {
                for (const char* field : {"items", "quests", "dialogues"}) {
                    if (ImGui::BeginTabItem(labelFor(field).c_str())) {
                        ImGui::BeginChild("records");
                        const auto entries = root.value(field, Json::array());
                        if (entries.is_array())
                            showArray(view, entries, std::string("/") + field, "", field);
                        else if (ImGui::Button("Replace invalid list"))
                            view.set(std::string("/") + field, Json::array());
                        ImGui::EndChild();
                        ImGui::EndTabItem();
                    }
                }
                ImGui::EndTabBar();
            }
        } catch (const std::exception& e) {
            ImGui::TextWrapped("%s", e.what());
            if (ImGui::Button("Start with empty data")) {
                try {
                    doc.replace("", "{}");
                } catch (const std::exception& failed) {
                    error = failed.what();
                }
            }
        }
    }
    ImGui::End();
}
}

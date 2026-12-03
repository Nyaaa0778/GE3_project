#include "GlobalVariables.h"

#include <cstring>
#include <filesystem>
#include <fstream>
#include <json.hpp>

#ifdef USE_IMGUI
#include <imgui.h>
#endif

using json = nlohmann::json;

GlobalVariables* GlobalVariables::GetInstance() {
	static GlobalVariables instance;
	return &instance;
}

void GlobalVariables::CreateGroup(const std::string& groupName) {
	datas_[groupName];
}

void GlobalVariables::Update() {
#ifdef USE_IMGUI
	if (!ImGui::Begin("GlobalVariables", nullptr, ImGuiWindowFlags_MenuBar)) {
		ImGui::End();
		return;
	}

	if (ImGui::BeginMenuBar()) {
		if (ImGui::BeginMenu("File")) {
			if (ImGui::MenuItem("Save All")) {
				SaveAll();
				statusMessage_ = "Saved all config files.";
			}
			if (ImGui::MenuItem("Reload All")) {
				LoadFiles();
				statusMessage_ = "Reloaded all config files.";
			}
			ImGui::EndMenu();
		}
		ImGui::EndMenuBar();
	}

	if (!statusMessage_.empty()) {
		ImGui::TextColored(ImVec4(0.4f, 1.0f, 0.5f, 1.0f), "%s", statusMessage_.c_str());
		ImGui::Separator();
	}

	for (auto& [groupName, group] : datas_) {
		if (!ImGui::CollapsingHeader(groupName.c_str())) {
			continue;
		}

		ImGui::PushID(groupName.c_str());

		for (auto& [itemName, item] : group.items) {
			if (std::holds_alternative<int32_t>(item.value)) {
				int32_t* ptr = std::get_if<int32_t>(&item.value);
				ImGui::DragInt(itemName.c_str(), ptr, 1.0f);
			} else if (std::holds_alternative<float>(item.value)) {
				float* ptr = std::get_if<float>(&item.value);
				ImGui::DragFloat(itemName.c_str(), ptr, 0.01f);
			} else if (std::holds_alternative<bool>(item.value)) {
				bool* ptr = std::get_if<bool>(&item.value);
				ImGui::Checkbox(itemName.c_str(), ptr);
			} else if (std::holds_alternative<std::string>(item.value)) {
				std::string* ptr = std::get_if<std::string>(&item.value);
				char buf[256] = {};
				strncpy_s(buf, sizeof(buf), ptr->c_str(), _TRUNCATE);
				if (ImGui::InputText(itemName.c_str(), buf, sizeof(buf))) {
					*ptr = buf;
				}
			} else if (std::holds_alternative<Vector2>(item.value)) {
				Vector2* ptr = std::get_if<Vector2>(&item.value);
				ImGui::DragFloat2(itemName.c_str(), &ptr->x, 0.05f);
			} else if (std::holds_alternative<Vector3>(item.value)) {
				Vector3* ptr = std::get_if<Vector3>(&item.value);
				ImGui::DragFloat3(itemName.c_str(), &ptr->x, 0.05f);
			} else if (std::holds_alternative<Vector4>(item.value)) {
				Vector4* ptr = std::get_if<Vector4>(&item.value);
				bool isColor = (itemName.find("Color") != std::string::npos) ||
				               (itemName.find("color") != std::string::npos);
				if (isColor) {
					ImGui::ColorEdit4(itemName.c_str(), &ptr->x);
				} else {
					ImGui::DragFloat4(itemName.c_str(), &ptr->x, 0.05f);
				}
			}
		}

		ImGui::Spacing();
		if (ImGui::Button("Save")) {
			SaveFile(groupName);
			statusMessage_ = "Saved " + groupName + ".json";
		}
		ImGui::SameLine();
		if (ImGui::Button("Reload")) {
			LoadFile(groupName);
			statusMessage_ = "Reloaded " + groupName + ".json";
		}
		ImGui::Separator();

		ImGui::PopID();
	}

	ImGui::End();
#endif
}

void GlobalVariables::LoadFiles() {
	std::filesystem::path dir(kDirectoryPath);
	if (!std::filesystem::exists(dir)) {
		return;
	}

	for (const auto& entry : std::filesystem::directory_iterator(dir)) {
		if (!entry.is_regular_file()) {
			continue;
		}
		const std::filesystem::path& filePath = entry.path();
		if (filePath.extension() != ".json") {
			continue;
		}
		LoadFile(filePath.stem().string());
	}
}

void GlobalVariables::LoadFile(const std::string& groupName) {
	std::string filePath = kDirectoryPath + groupName + ".json";
	std::ifstream ifs(filePath);
	if (ifs.fail()) {
		return;
	}

	json root;
	try {
		ifs >> root;
	} catch (...) {
		ifs.close();
		return;
	}
	ifs.close();

	auto itGroup = root.find(groupName);
	if (itGroup == root.end() || !itGroup->is_object()) {
		return;
	}

	CreateGroup(groupName);

	for (auto itItem = itGroup->begin(); itItem != itGroup->end(); ++itItem) {
		const std::string& itemName = itItem.key();
		const json& val = itItem.value();

		if (val.is_boolean()) {
			SetValue(groupName, itemName, val.get<bool>());
		} else if (val.is_number_integer()) {
			// 既にfloatとして登録済みのキーならfloatに維持
			auto& items = datas_[groupName].items;
			auto existing = items.find(itemName);
			if (existing != items.end() && std::holds_alternative<float>(existing->second.value)) {
				SetValue(groupName, itemName, static_cast<float>(val.get<int32_t>()));
			} else {
				SetValue(groupName, itemName, val.get<int32_t>());
			}
		} else if (val.is_number_float()) {
			SetValue(groupName, itemName, val.get<float>());
		} else if (val.is_string()) {
			SetValue(groupName, itemName, val.get<std::string>());
		} else if (val.is_array()) {
			if (val.size() == 2) {
				SetValue(groupName, itemName, Vector2{ val[0].get<float>(), val[1].get<float>() });
			} else if (val.size() == 3) {
				SetValue(groupName, itemName, Vector3{ val[0].get<float>(), val[1].get<float>(), val[2].get<float>() });
			} else if (val.size() == 4) {
				SetValue(groupName, itemName, Vector4{ val[0].get<float>(), val[1].get<float>(), val[2].get<float>(), val[3].get<float>() });
			}
		}
	}
}

void GlobalVariables::SaveFile(const std::string& groupName) {
	auto itGroup = datas_.find(groupName);
	if (itGroup == datas_.end()) {
		return;
	}

	json root = json::object();
	root[groupName] = json::object();

	for (const auto& [itemName, item] : itGroup->second.items) {
		if (std::holds_alternative<int32_t>(item.value)) {
			root[groupName][itemName] = std::get<int32_t>(item.value);
		} else if (std::holds_alternative<float>(item.value)) {
			root[groupName][itemName] = std::get<float>(item.value);
		} else if (std::holds_alternative<bool>(item.value)) {
			root[groupName][itemName] = std::get<bool>(item.value);
		} else if (std::holds_alternative<std::string>(item.value)) {
			root[groupName][itemName] = std::get<std::string>(item.value);
		} else if (std::holds_alternative<Vector2>(item.value)) {
			const Vector2& v = std::get<Vector2>(item.value);
			root[groupName][itemName] = json::array({ v.x, v.y });
		} else if (std::holds_alternative<Vector3>(item.value)) {
			const Vector3& v = std::get<Vector3>(item.value);
			root[groupName][itemName] = json::array({ v.x, v.y, v.z });
		} else if (std::holds_alternative<Vector4>(item.value)) {
			const Vector4& v = std::get<Vector4>(item.value);
			root[groupName][itemName] = json::array({ v.x, v.y, v.z, v.w });
		}
	}

	std::filesystem::path dir(kDirectoryPath);
	if (!std::filesystem::exists(dir)) {
		std::filesystem::create_directories(dir);
	}

	std::string filePath = kDirectoryPath + groupName + ".json";
	std::ofstream ofs(filePath);
	if (ofs.fail()) {
		return;
	}

	ofs << std::setw(4) << root << std::endl;
	ofs.close();
}

void GlobalVariables::SaveAll() {
	for (const auto& [groupName, group] : datas_) {
		SaveFile(groupName);
	}
}

void GlobalVariables::AddItem(const std::string& groupName, const std::string& key, int32_t value) {
	Group& group = datas_[groupName];
	auto it = group.items.find(key);
	if (it == group.items.end()) {
		group.items[key] = Item{ value };
	} else if (std::holds_alternative<float>(it->second.value)) {
		it->second.value = static_cast<int32_t>(std::get<float>(it->second.value));
	}
}

void GlobalVariables::AddItem(const std::string& groupName, const std::string& key, float value) {
	Group& group = datas_[groupName];
	auto it = group.items.find(key);
	if (it == group.items.end()) {
		group.items[key] = Item{ value };
	} else if (std::holds_alternative<int32_t>(it->second.value)) {
		it->second.value = static_cast<float>(std::get<int32_t>(it->second.value));
	}
}

void GlobalVariables::AddItem(const std::string& groupName, const std::string& key, bool value) {
	Group& group = datas_[groupName];
	if (group.items.find(key) == group.items.end()) {
		group.items[key] = Item{ value };
	}
}

void GlobalVariables::AddItem(const std::string& groupName, const std::string& key, const std::string& value) {
	Group& group = datas_[groupName];
	if (group.items.find(key) == group.items.end()) {
		group.items[key] = Item{ value };
	}
}

void GlobalVariables::AddItem(const std::string& groupName, const std::string& key, const Vector2& value) {
	Group& group = datas_[groupName];
	if (group.items.find(key) == group.items.end()) {
		group.items[key] = Item{ value };
	}
}

void GlobalVariables::AddItem(const std::string& groupName, const std::string& key, const Vector3& value) {
	Group& group = datas_[groupName];
	if (group.items.find(key) == group.items.end()) {
		group.items[key] = Item{ value };
	}
}

void GlobalVariables::AddItem(const std::string& groupName, const std::string& key, const Vector4& value) {
	Group& group = datas_[groupName];
	if (group.items.find(key) == group.items.end()) {
		group.items[key] = Item{ value };
	}
}

void GlobalVariables::SetValue(const std::string& groupName, const std::string& key, int32_t value) {
	datas_[groupName].items[key] = Item{ value };
}

void GlobalVariables::SetValue(const std::string& groupName, const std::string& key, float value) {
	datas_[groupName].items[key] = Item{ value };
}

void GlobalVariables::SetValue(const std::string& groupName, const std::string& key, bool value) {
	datas_[groupName].items[key] = Item{ value };
}

void GlobalVariables::SetValue(const std::string& groupName, const std::string& key, const std::string& value) {
	datas_[groupName].items[key] = Item{ value };
}

void GlobalVariables::SetValue(const std::string& groupName, const std::string& key, const Vector2& value) {
	datas_[groupName].items[key] = Item{ value };
}

void GlobalVariables::SetValue(const std::string& groupName, const std::string& key, const Vector3& value) {
	datas_[groupName].items[key] = Item{ value };
}

void GlobalVariables::SetValue(const std::string& groupName, const std::string& key, const Vector4& value) {
	datas_[groupName].items[key] = Item{ value };
}

int32_t GlobalVariables::GetIntValue(const std::string& groupName, const std::string& key, int32_t defaultValue) const {
	auto itGroup = datas_.find(groupName);
	if (itGroup == datas_.end()) {
		return defaultValue;
	}
	auto itItem = itGroup->second.items.find(key);
	if (itItem == itGroup->second.items.end()) {
		return defaultValue;
	}
	if (const auto* val = std::get_if<int32_t>(&itItem->second.value)) {
		return *val;
	}
	if (const auto* val = std::get_if<float>(&itItem->second.value)) {
		return static_cast<int32_t>(*val);
	}
	return defaultValue;
}

float GlobalVariables::GetFloatValue(const std::string& groupName, const std::string& key, float defaultValue) const {
	auto itGroup = datas_.find(groupName);
	if (itGroup == datas_.end()) {
		return defaultValue;
	}
	auto itItem = itGroup->second.items.find(key);
	if (itItem == itGroup->second.items.end()) {
		return defaultValue;
	}
	if (const auto* val = std::get_if<float>(&itItem->second.value)) {
		return *val;
	}
	if (const auto* val = std::get_if<int32_t>(&itItem->second.value)) {
		return static_cast<float>(*val);
	}
	return defaultValue;
}

bool GlobalVariables::GetBoolValue(const std::string& groupName, const std::string& key, bool defaultValue) const {
	auto itGroup = datas_.find(groupName);
	if (itGroup == datas_.end()) {
		return defaultValue;
	}
	auto itItem = itGroup->second.items.find(key);
	if (itItem == itGroup->second.items.end()) {
		return defaultValue;
	}
	if (const auto* val = std::get_if<bool>(&itItem->second.value)) {
		return *val;
	}
	return defaultValue;
}

std::string GlobalVariables::GetStringValue(const std::string& groupName, const std::string& key, const std::string& defaultValue) const {
	auto itGroup = datas_.find(groupName);
	if (itGroup == datas_.end()) {
		return defaultValue;
	}
	auto itItem = itGroup->second.items.find(key);
	if (itItem == itGroup->second.items.end()) {
		return defaultValue;
	}
	if (const auto* val = std::get_if<std::string>(&itItem->second.value)) {
		return *val;
	}
	return defaultValue;
}

Vector2 GlobalVariables::GetVector2Value(const std::string& groupName, const std::string& key, const Vector2& defaultValue) const {
	auto itGroup = datas_.find(groupName);
	if (itGroup == datas_.end()) {
		return defaultValue;
	}
	auto itItem = itGroup->second.items.find(key);
	if (itItem == itGroup->second.items.end()) {
		return defaultValue;
	}
	if (const auto* val = std::get_if<Vector2>(&itItem->second.value)) {
		return *val;
	}
	return defaultValue;
}

Vector3 GlobalVariables::GetVector3Value(const std::string& groupName, const std::string& key, const Vector3& defaultValue) const {
	auto itGroup = datas_.find(groupName);
	if (itGroup == datas_.end()) {
		return defaultValue;
	}
	auto itItem = itGroup->second.items.find(key);
	if (itItem == itGroup->second.items.end()) {
		return defaultValue;
	}
	if (const auto* val = std::get_if<Vector3>(&itItem->second.value)) {
		return *val;
	}
	return defaultValue;
}

Vector4 GlobalVariables::GetVector4Value(const std::string& groupName, const std::string& key, const Vector4& defaultValue) const {
	auto itGroup = datas_.find(groupName);
	if (itGroup == datas_.end()) {
		return defaultValue;
	}
	auto itItem = itGroup->second.items.find(key);
	if (itItem == itGroup->second.items.end()) {
		return defaultValue;
	}
	if (const auto* val = std::get_if<Vector4>(&itItem->second.value)) {
		return *val;
	}
	return defaultValue;
}

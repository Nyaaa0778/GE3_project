#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <variant>

#include "Vector2.h"
#include "Vector3.h"
#include "Vector4.h"

namespace MyEngine {

/// <summary>
/// 調整パラメータをグループ別JSONファイルとして外部管理し、
/// ImGuiからリアルタイム編集・保存・再読み込みを行う基盤クラス
/// </summary>
class GlobalVariables {
public:
	using ItemValue = std::variant<int32_t, float, bool, std::string, Vector2, Vector3, Vector4>;

	struct Item {
		ItemValue value;
	};

	struct Group {
		std::map<std::string, Item> items;
	};

public:
	static GlobalVariables* GetInstance();

	/// <summary>
	/// グループを作成（既に存在する場合は何もしない）
	/// </summary>
	void CreateGroup(const std::string& groupName);

	/// <summary>
	/// 毎フレーム更新（ImGui編集ウィンドウの描画）
	/// </summary>
	void Update();

	/// <summary>
	/// 全グループのJSONファイルを一括読み込み
	/// </summary>
	void LoadFiles();

	/// <summary>
	/// 指定グループのJSONファイルを読み込み
	/// </summary>
	void LoadFile(const std::string& groupName);

	/// <summary>
	/// 指定グループのパラメータをJSONファイルに書き出し
	/// </summary>
	void SaveFile(const std::string& groupName);

	/// <summary>
	/// 全グループのパラメータをJSONファイルに一括書き出し
	/// </summary>
	void SaveAll();

	// ------------------------------------
	// 値の登録（未登録時のみデフォルト値をセット、既存JSON値を優先）
	// ------------------------------------
	void AddItem(const std::string& groupName, const std::string& key, int32_t value);
	void AddItem(const std::string& groupName, const std::string& key, float value);
	void AddItem(const std::string& groupName, const std::string& key, bool value);
	void AddItem(const std::string& groupName, const std::string& key, const std::string& value);
	void AddItem(const std::string& groupName, const std::string& key, const Vector2& value);
	void AddItem(const std::string& groupName, const std::string& key, const Vector3& value);
	void AddItem(const std::string& groupName, const std::string& key, const Vector4& value);

	// ------------------------------------
	// 値の上書き設定
	// ------------------------------------
	void SetValue(const std::string& groupName, const std::string& key, int32_t value);
	void SetValue(const std::string& groupName, const std::string& key, float value);
	void SetValue(const std::string& groupName, const std::string& key, bool value);
	void SetValue(const std::string& groupName, const std::string& key, const std::string& value);
	void SetValue(const std::string& groupName, const std::string& key, const Vector2& value);
	void SetValue(const std::string& groupName, const std::string& key, const Vector3& value);
	void SetValue(const std::string& groupName, const std::string& key, const Vector4& value);

	// ------------------------------------
	// 値の取得（未登録時はデフォルト値を返す）
	// ------------------------------------
	int32_t GetIntValue(const std::string& groupName, const std::string& key, int32_t defaultValue = 0) const;
	float GetFloatValue(const std::string& groupName, const std::string& key, float defaultValue = 0.0f) const;
	bool GetBoolValue(const std::string& groupName, const std::string& key, bool defaultValue = false) const;
	std::string GetStringValue(const std::string& groupName, const std::string& key, const std::string& defaultValue = "") const;
	Vector2 GetVector2Value(const std::string& groupName, const std::string& key, const Vector2& defaultValue = {}) const;
	Vector3 GetVector3Value(const std::string& groupName, const std::string& key, const Vector3& defaultValue = {}) const;
	Vector4 GetVector4Value(const std::string& groupName, const std::string& key, const Vector4& defaultValue = {}) const;

private:
	GlobalVariables() = default;
	~GlobalVariables() = default;
	GlobalVariables(const GlobalVariables&) = delete;
	GlobalVariables& operator=(const GlobalVariables&) = delete;

	const Item* FindItem(const std::string& groupName, const std::string& key) const;

	template<typename T>
	void AddItemImpl(const std::string& groupName, const std::string& key, const T& value);

	template<typename T>
	void SetValueImpl(const std::string& groupName, const std::string& key, const T& value);

	template<typename T>
	T GetValueImpl(const std::string& groupName, const std::string& key, const T& defaultValue) const;

private:
	// 全データ（グループ名 -> グループ）
	std::map<std::string, Group> datas_;

	// 保存先ディレクトリ
	static inline const std::string kDirectoryPath = "resources/configs/";

	// ImGuiステータス表示用
	std::string statusMessage_;
};

} // namespace MyEngine

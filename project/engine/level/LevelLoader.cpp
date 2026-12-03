#include "LevelLoader.h"

#include <fstream>

namespace MyEngine {

std::unique_ptr<LevelData> LevelLoader::Load(const std::string& filename) {
    // 連結して古パスを得る
    const std::string fullpath = kDefaultBaseDirectory + filename + kExtension;

    // ファイルストリーム
    std::ifstream file;

    // ファイルを開く
    file.open(fullpath);
    // ファイルをオープン失敗チェック
    if (file.fail()) { assert(0); }

    // JSON文字列から解凍したデータ
    nlohmann::json deserialized;

    // 解凍
    file >> deserialized;

    // 正しいレベルデータファイルかチェック
    assert(deserialized.is_object());
    assert(deserialized.contains("name"));
    assert(deserialized["name"].is_string());

    // name を文字列として取得
    std::string name = deserialized["name"].get<std::string>();
    // 正しいレベルデータファイルかチェック
    assert(name.compare("scene") == 0);

    // レベルデータ格納用インスタンスを生成
    std::unique_ptr<LevelData> levelData = std::make_unique<LevelData>();

    // rail_splineの読み込み
    if (deserialized.contains("rail_spline")) {
        for (const auto& point : deserialized["rail_spline"]) {
            if (point.is_array() && point.size() >= 3) {
                levelData->railSpline.push_back({
                    point[0].get<float>(),
                    point[1].get<float>(),
                    point[2].get<float>()
                });
            }
        }
    } else if (deserialized.contains("objects")) {
        // Fallback: type "CURVE" のオブジェクトを検索し、control_points を取得
        for (const auto& obj : deserialized["objects"]) {
            if (obj.contains("type") && obj["type"].get<std::string>() == "CURVE") {
                if (obj.contains("control_points")) {
                    for (const auto& pt : obj["control_points"]) {
                        if (pt.is_array() && pt.size() >= 3) {
                            levelData->railSpline.push_back({
                                pt[0].get<float>(),
                                pt[1].get<float>(),
                                pt[2].get<float>()
                            });
                        }
                    }
                }
                break;
            }
        }
    }

    // objects の全オブジェクトを走査
    for (nlohmann::json& object : deserialized["objects"]) {
        assert(object.contains("type"));

        ParseObject(object, levelData.get());
    }

    return levelData;
}

void LevelLoader::ParseObject(const nlohmann::json& object, LevelData* levelData) {

    if (object.contains("disabled")) {
        bool disabled = object["disabled"].get<bool>();
        if (disabled) {
            // 配置しない（再帰関数から抜けることで、このオブジェクトと子オブジェクトの生成をスキップ）
            return;
        }
    }

    // 種類のチェック
    std::string type = object["type"].get<std::string>();

    if (type.compare("MESH") == 0) {
        // メッシュ
            // 要素追加
        levelData->objects.emplace_back(LevelData::ObjectData{});
        // 追加した要素の参照を得る
        LevelData::ObjectData& objectData = levelData->objects.back();

        if (object.contains("file_name")) {
            // ファイル名
            objectData.filename = object["file_name"].get<std::string>();
        } else if (object.contains("name")) {
            // name からファイル名を推測するフォールバック
            std::string name = object["name"].get<std::string>();
            if (name == "Cube" || name == "cube") {
                objectData.filename = "cube";
            } else if (name.find("ICO") != std::string::npos || name.find("Sphere") != std::string::npos || name.find("sphere") != std::string::npos) {
                objectData.filename = "sphere";
            } else {
                objectData.filename = name;
            }
        }

        // トランスフォームのパラメータ読み込み
        const nlohmann::json& transform = object["transform"];
        // 平行移動 (すでにエクスポーターでスワップ済みのため直読み)
        objectData.translation = {(float) transform["translation"][0], (float) transform["translation"][1], (float) transform["translation"][2]};
        // 回転 (すでにエクスポーターでラジアンに変換されているため直読み)
        objectData.rotation = {
            (float) transform["rotation"][0],
            (float) transform["rotation"][1],
            (float) transform["rotation"][2]
        };
        // 拡縮
        objectData.scaling = {(float) transform["scaling"][0], (float) transform["scaling"][1], (float) transform["scaling"][2]};
    } else if (type.compare("PlayerSpawn") == 0) {
        // オブジェクトの初期位置
        levelData->spawners.emplace_back(LevelData::SpawnerData{});
        LevelData::SpawnerData& spawnerData = levelData->spawners.back();

        // エディタ側で仕込んだ文字列（種類）を読み込む
        if (object.contains("entity_type")) {
            spawnerData.entityType = object["entity_type"].get<std::string>();
        } else if (object.contains("name")) {
            // カスタムプロパティが無ければオブジェクト名で代用するなどの工夫もアリ
            spawnerData.entityType = object["name"].get<std::string>();
        }

        // 出現時間を読み込む
        if (object.contains("spawn_time")) {
            spawnerData.spawnTime = object["spawn_time"].get<float>();
        } else {
            spawnerData.spawnTime = 0.0f;
        }

        const nlohmann::json& transform = object["transform"];
        // 平行移動の数値を書き込む
        spawnerData.translation = {
            (float) transform["translation"][0],
            (float) transform["translation"][1],
            (float) transform["translation"][2]
        };
        // 回転の数値をラジアンで書き込む
        spawnerData.rotation = {
            (float) transform["rotation"][0],
            (float) transform["rotation"][1],
            (float) transform["rotation"][2]
        };
        // 拡縮の数値を書き込む
        if (transform.contains("scaling")) {
            spawnerData.scaling = {
                (float) transform["scaling"][0],
                (float) transform["scaling"][1],
                (float) transform["scaling"][2]
            };
        }
    } else if (type.compare("CAMERA") == 0) {
        // カメラ
        levelData->cameras.emplace_back(LevelData::CameraData{});
        LevelData::CameraData& cameraData = levelData->cameras.back();

        const nlohmann::json& transform = object["transform"];
        // 平行移動 (すでにエクスポーターでスワップ済みのため直読み)
        cameraData.translation = {(float) transform["translation"][0], (float) transform["translation"][1], (float) transform["translation"][2]};
        // 回転 (すでにエクスポーターでラジアンに変換されているため、90度(1.570796f)オフセットのみ適用)
        float rx = (float) transform["rotation"][0];
        float ry = (float) transform["rotation"][1];
        float rz = (float) transform["rotation"][2];
        cameraData.rotation = {
            1.570796f + rx,
            ry,
            rz
        };
    } else if (type.compare("LIGHT") == 0) {
        // ライト
        levelData->lights.emplace_back(LevelData::LightData{});
        LevelData::LightData& lightData = levelData->lights.back();

        const nlohmann::json& transform = object["transform"];
        // 平行移動 (すでにエクスポーターでスワップ済みのため直読み)
        lightData.translation = {(float) transform["translation"][0], (float) transform["translation"][1], (float) transform["translation"][2]};
        // 回転 (すでにエクスポーターでラジアンに変換されているため直読み)
        lightData.rotation = {
            (float) transform["rotation"][0],
            (float) transform["rotation"][1],
            (float) transform["rotation"][2]
        };
    }

    // オブジェクト走査を再帰関数にまとめて、再帰呼出で枝を走査
    if (object.contains("children")) {
        for (const nlohmann::json& child : object["children"]) {
            // もう一度自分自身の関数を呼ぶ！（再帰呼び出し）
            ParseObject(child, levelData);
        }
    }
}

} // namespace MyEngine

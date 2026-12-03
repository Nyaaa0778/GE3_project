#pragma once

#include "IScene.h"
#include "WorldTransform.h"
#include "LevelData.h"
#include "Vector4.h"

#include <memory>
#include <vector>
#include <list>

namespace MyEngine {
	class Object3d;
	class Camera;
	class DebugCamera;
}
class RailCameraController;
class Player;
namespace MyEngine {
	class Level;
	class Skydome;
}
class EnemyBase;
class CounterBullet;
class Collider;
class Shockwave;
class Shake;
class LockOn;
class Goal;
namespace MyEngine {
	class Sprite;
}
class CityBackground;
class GameOverUI;
class GameClearUI;
class HomingAmmoUI;
enum class DroneFlightPattern;

class GamePlayScene : public MyEngine::IScene {
public:
	enum class Phase {
		kLeady,    // スタート準備
		kPlay,     // ゲームプレイ
		kClear,    // クリア
		kGameOver, // ゲームオーバー
	};

	Phase phase_ = Phase::kLeady;
public:
	GamePlayScene();
	~GamePlayScene();

	void Initialize() override;

	void Update() override;

	void Draw() override;

	void Finalize() override;

private:
	// ------------------------------------
	// レベル
	// ------------------------------------

	std::unique_ptr<MyEngine::Level> level_;

	// ------------------------------------
	// 自機
	// ------------------------------------

	std::unique_ptr<Player> player_;
	// モデル
	std::unique_ptr<MyEngine::Object3d> playerModel_;

	// ------------------------------------
	// ロックオン
	// ------------------------------------

	std::unique_ptr<LockOn> lockOn_;

	// ------------------------------------
	// カメラ
	// ------------------------------------

	std::unique_ptr<MyEngine::Camera> camera_;

	// レールカメラ
	std::unique_ptr<RailCameraController> railCamera_;

	// デバッグカメラ
	std::unique_ptr<MyEngine::DebugCamera> debugCamera_;
	bool useDebugCamera_ = false;

	// ------------------------------------
	// 背景 (黒スプライト & サイバー都市)
	// ------------------------------------
	std::unique_ptr<MyEngine::Sprite> backgroundSprite_;
	std::unique_ptr<CityBackground> cityBackground_;

	// ------------------------------------
	// 天球
	// ------------------------------------

	std::unique_ptr<MyEngine::Skydome> skydome_;

	// モデル
	std::unique_ptr<MyEngine::Object3d> skydomeModel_;

	// ------------------------------------
	// 敵
	// ------------------------------------

	std::unique_ptr<MyEngine::Object3d> enemyModel_;
	std::list<std::unique_ptr<EnemyBase>> enemies_;
	std::list<std::unique_ptr<CounterBullet>> counterBullets_;
	std::vector<MyEngine::LevelData::SpawnerData> pendingEnemies_;

	// ------------------------------------
	// エフェクト
	// ------------------------------------

	std::list<std::unique_ptr<Shockwave>> shockwaves_;
	std::unique_ptr<Shake> shake_;

	// ------------------------------------
	// ゴール & セキュリティゲート突破クリア演出
	// ------------------------------------
	enum class ClearStep {
		kHitStop,     // ゲート激突瞬間：画面が一瞬スローモーション（ヒットストップ＋ガラス亀裂）
		kGateShatter, // パリンッ！とガラス破砕＋無数のサイバー発光ボクセルが前方へ弾け飛び自機が突っ切る
		kClearUI,     // 突破完了後：STAGE CLEAR リザルト画面表示
	};
	std::unique_ptr<Goal> goal_;
	bool isGoalReached_ = false;
	ClearStep clearStep_ = ClearStep::kHitStop;
	float clearStepTimer_ = 0.0f;
	MyEngine::Vector3 clearImpactCamPos_ = {};
	MyEngine::Vector3 clearForwardDir_ = { 0.0f, 0.0f, 1.0f };
	uint32_t gateShatterSeHandle_ = 0;
	static constexpr float kGoalAppearDistance = 95.0f;     // ホログラムゲートが出現開始する自機との距離（メートル）
	static constexpr float kClearHitStopDuration = 0.30f;   // 激突時のスローモーション（ヒットストップ）時間（秒）
	static constexpr float kClearShatterDuration = 1.35f;   // ゲート破砕・ボクセル飛散＆突破演出時間（秒）

	// ------------------------------------
	// UI
	// ------------------------------------

	// プレイヤーのHP
	std::unique_ptr<MyEngine::Sprite> uiPlayerHp_;

	// ホーミング弾残弾 & リチャージUI
	std::unique_ptr<HomingAmmoUI> homingAmmoUI_;

	// スコア
	int score_ = 0;
	int prevScore_ = -1;

	// スコアUI
	static constexpr int kMaxScoreDigits = 5;
	std::vector<std::unique_ptr<MyEngine::Sprite>> uiScoreDigits_;

	// ------------------------------------
	// フェードアウト
	// ------------------------------------
	std::unique_ptr<MyEngine::Sprite> fadeSprite_;
	float fadeAlpha_ = 0.0f;
	float gameOverWaitTimer_ = 0.0f;
	float clearWaitTimer_ = 0.0f;
	static constexpr float kGameOverFadeDuration = 1.0f; // 破壊演出後のフェードアウト時間（秒）
	static constexpr float kClearFadeDuration = 1.5f;    // ゴール到達後のフェードアウト時間（秒）
	static constexpr float kClearWaitDuration = 0.5f;    // フェード完了後の余韻待機時間（秒）
	static constexpr float kPlayerOffsetZ = 20.0f;       // レールカメラに対する自機の前方オフセット（メートル）
	std::unique_ptr<GameClearUI> gameClearUI_;
	int killedEnemyCount_ = 0;

	// ------------------------------------
	// ゲームオーバー演出UI
	// ------------------------------------
	enum class GameOverStep {
		kPlayerDisappearing, // 自機の消滅演出中（ディゾルブ＋破片散乱）
		kGameOverUI,         // 消滅完了後：背景暗転＋GAMEOVER文字＋グリッチ
	};
	GameOverStep gameOverStep_ = GameOverStep::kPlayerDisappearing;
	float playerDisappearTimer_ = 0.0f;
	static constexpr float kPlayerDisappearPostWait = 0.40f; // 消滅完了後の余韻待機時間（秒）
	std::unique_ptr<GameOverUI> gameOverUI_;
	bool isPlayerDestroyEffectTriggered_ = false; // 撃破時演出発生済みフラグ
	bool isOuterBreakTriggered_ = false;          // 外殻（二十面体）崩壊トリガー
	bool isMiddleBreakTriggered_ = false;         // 中間層（十二面体・リング）崩壊トリガー
	bool isCoreBreakTriggered_ = false;           // 中心核臨界爆散トリガー

	// ------------------------------------
	// ステージ開始カメラ演出 (Phase::kLeady)
	// ------------------------------------
	float introCameraTimer_ = 0.0f;
	float introCameraDuration_ = 3.8f; // カメラ移動時間（秒）
	float playerMaterializeLeadTime_ = 1.2f; // カメラ移動完了の何秒前にPlayer生成を開始するか（秒）
	float playerMaterializeTimer_ = 0.0f; // プレイヤー出現・形成タイマー
	float playerMaterializeDuration_ = 1.4f; // プレイヤー形成時間（秒）
	static constexpr float kPlayerMaterializePostWait = 0.25f; // 形成完了後の余韻待機時間（秒）
	MyEngine::Vector3 introStartOffset_ = { 65.0f, 55.0f, 45.0f }; // ゴールからのオフセット（ゴール斜め右上空から全景を俯瞰）
	MyEngine::Vector3 introSideOffset_ = { 80.0f, 40.0f, 20.0f };  // ステージ中央横の旋回オフセット
	MyEngine::Vector3 introApproachOffset_ = { 35.0f, 15.0f, -25.0f }; // スタート後方アプローチオフセット
	float introStartFov_ = 0.65f; // 開始時FOV（広角）
	float introEndFov_ = 0.45f;   // 通常時FOV
	bool playerMaterializedEffectTriggered_ = false; // 形成完了エフェクト発生済みフラグ

private:

	// ステージ開始時のイントロカメラ演出更新
	void UpdateIntroCamera();

	// 調整パラメータの登録・反映
	void RegisterGlobalVariables();
	void ApplyGlobalVariables();

	// ドローン編隊の生成
	void SpawnDroneFormation(const MyEngine::Vector3& basePos, DroneFlightPattern pattern, int count = 4);

	// 敵スポーナーデータから敵を生成
	void SpawnEnemyFromSpawner(const MyEngine::LevelData::SpawnerData& spawner);

	// 共通サイバーバースト演出（全方位光粒子＋デジタルグリッチボックス＋シェイク）
	struct CyberBurstEffectParam {
		int circleCount = 12;
		float circleMinSpeed = 2.0f;
		float circleSpeedRange = 2.5f;
		float circlePitchRange = 1.4f;
		std::vector<MyEngine::Vector4> circleColors;
		float circleScale = 0.12f;
		float circleLife = 0.40f;

		int boxCount = 4;
		float boxSpeedRange = 4.0f;
		MyEngine::Vector4 boxColor = { 1.0f, 1.0f, 1.0f, 0.85f };
		float boxScale = 0.12f;
		float boxLife = 0.35f;

		float shakeDuration = 0.10f;
		float shakeMagnitude = 0.10f;
	};
	void EmitCyberBurstEffect(const MyEngine::Vector3& origin, const CyberBurstEffectParam& param);

	// 全ての衝突判定をチェック
	void CheckAllCollisions();

	// フェーズチェンジ
	void ChangePhase(Phase nextPhase);

	// ImGuiの更新
	void UpdateImGui();
};


#pragma once

#include <memory>
#include <deque>
#include <Vector4.h>
#include "EnemyBase.h"

class Player;
namespace MyEngine {
	class WireframeObject;
}

/// <summary>
/// カウンター攻撃を行う敵
/// 出現時から常時カウンター待ち状態（赤い本体＋前面に六角形エネルギーシールド展開）で、
/// プレイヤーに対して攻撃する瞬間（kAttackOpen）のみカウンターを解除して無防備になる。
/// カウンター待ち中に撃たれると、ダメージを受けずに弾をプレイヤーへそのまま跳ね返す。
/// </summary>
class CounterEnemy : public EnemyBase {
public:
	enum class Stance {
		kCounterStance, // カウンター待ち状態（デフォルト：赤発光＆盾展開。撃つと弾を跳ね返す）
		kAttackOpen,    // 攻撃瞬間・カウンター解除（盾が消えシアン/ゴールドに変化：撃破チャンス！）
	};

public:
	CounterEnemy();
	~CounterEnemy() override;

	/// <summary>
	/// 初期化
	/// </summary>
	void Initialize(MyEngine::Object3d* model, MyEngine::Camera* camera, const MyEngine::Vector3& pos, const Player* player);

	/// <summary>
	/// 更新
	/// </summary>
	void Update() override;

	/// <summary>
	/// 描画
	/// </summary>
	void Draw() override;

	/// <summary>
	/// 衝突時の処理
	/// </summary>
	void OnCollision() override;

	/// <summary>
	/// スコア値取得（駆け引きが必要な強敵なので高スコア）
	/// </summary>
	int GetScore() const override;

	/// <summary>
	/// カウンター構え中か（死亡していない限り kCounterStance 中は常に true）
	/// </summary>
	bool IsCountering() const override { return IsAlive() && stance_ == Stance::kCounterStance; }

	/// <summary>
	/// カウンター発動時（プレイヤーの弾を跳ね返した瞬間）の処理
	/// </summary>
	void OnCounterTriggered(const MyEngine::Vector3& bulletPos) override;

	/// <summary>
	/// 跳ね返し弾・攻撃弾の発射リクエストを1件取り出す
	/// </summary>
	bool ConsumeCounterShotRequest(MyEngine::Vector3& outOrigin, float& outSpeed) override;

	Stance GetStance() const { return stance_; }

private:
	struct ShotRequest {
		MyEngine::Vector3 origin = {};
		float speed = 50.0f;
	};

	// 構え・攻撃サイクルの更新
	void UpdateStance(float dt);

	// 移動・ホバリングの更新
	void UpdateMovement(float dt);

	// 幾何学ビジュアル（本体＋エネルギーシールド）の生成と更新
	void InitializeVisuals();
	void UpdateVisuals(float dt);

	// 出現演出（漸進生成）オーバーライド
	void UpdateSpawnVisuals(float materializeProgress, float dt) override;
	void DrawSpawningBody(float materializeProgress) override;
	void OnSpawnComplete() override;

	// 現在の構えに応じた本体カラーを取得
	MyEngine::Vector4 GetCurrentBodyColor() const;

private:
	const Player* player_ = nullptr;

	// 現在の構えとタイマー（初期状態からカウンター待ち！）
	Stance stance_ = Stance::kCounterStance;
	float stanceTimer_ = 0.0f;
	float totalTime_ = 0.0f;
	bool hasFiredInCurrentOpen_ = false;

	// 各構えの継続時間（秒）
	static constexpr float kCounterWaitDuration = 2.5f; // カウンター待ち時間（この後、攻撃のため解除）
	static constexpr float kAttackChargeTime = 0.55f;   // 攻撃解除開始〜弾発射までの予備動作
	static constexpr float kAttackOpenDuration = 1.45f; // 攻撃解除の総時間（チャージ＋発射後の隙）

	// 弾速（m/s）
	static constexpr float kReflectedBulletSpeed = 52.0f; // 跳ね返し弾の速度
	static constexpr float kAttackBulletSpeed = 36.0f;    // 敵自身の通常攻撃弾の速度

	// 並走・ホバリング制御
	bool isEngaged_ = false;
	bool isRetreating_ = false;
	float engageTimer_ = 0.0f;
	MyEngine::Vector3 hoverAnchorOffset_ = { 0.0f, 0.0f, 0.0f };
	static constexpr float kEngageDistance = 55.0f; // 交戦開始距離
	static constexpr float kHoverOffsetZ = 28.0f;   // プレイヤー前方の維持距離
	static constexpr float kMaxEngageTime = 12.0f;  // 最大交戦時間（秒）

	// 当たり判定の大きさ
	static constexpr MyEngine::Vector3 kCollisionSize = { 1.6f, 1.6f, 1.6f };

	// カウンター発動時の演出（白フラッシュ＆バウンス）
	float reflectFlashTimer_ = 0.0f;
	static constexpr float kReflectFlashDuration = 0.22f;

	// 跳ね返し弾・攻撃弾の生成リクエストキュー
	std::deque<ShotRequest> shotRequests_;

	// 本体＆エネルギーシールド（盾）ビジュアル（独自WireframeObjectで色変化を確実に反映）
	std::unique_ptr<MyEngine::WireframeObject> bodyShell_;
	std::unique_ptr<MyEngine::WireframeObject> bodyCore_;
	std::unique_ptr<MyEngine::WireframeObject> shieldHex_;       // 3重六角形ハニカムバリア（半透明赤発光面＋エッジ）
	std::unique_ptr<MyEngine::WireframeObject> shieldStar_;      // 逆回転する六芒星エネルギーフレーム
	std::unique_ptr<MyEngine::WireframeObject> shieldOuterRing_; // 外周ノッチ付き警告アーマーリング
	std::unique_ptr<MyEngine::WireframeObject> shieldPulseRing_; // 外側へ広がり続けるエネルギー波紋リング
	std::unique_ptr<MyEngine::WireframeObject> shieldCross_;     // 中央のカウンター警告「×」マーク
	float shieldScale_ = 1.0f;
	float shieldRotZ_ = 0.0f;
	float ringRotZ_ = 0.0f;
	float pulsePhase_ = 0.0f;
};

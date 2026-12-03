#pragma once

#include <memory>
#include <Vector3.h>
#include <Vector4.h>

#include "WorldTransform.h"
#include "Collider.h"

namespace MyEngine {
	class Object3d;
	class Camera;
	class WireframeObject;
}

class EnemyBase : public Collider {
public:
	enum class EnemyState {
		kSpawning, // 出現演出中（警告表示 ➔ 徐々に実体化。当たり判定・ロックオンなし）
		kAlive,    // 通常生存（行動中・当たり判定あり）
		kDying,    // 死亡演出中（グリッチ中・当たり判定なし）
		kDead,     // 死亡完了（破棄待ち）
	};

public:
	EnemyBase();
	virtual ~EnemyBase();

	virtual void Initialize(MyEngine::Object3d* model, MyEngine::Camera* camera, const MyEngine::Vector3& pos);
	virtual void Update();
	virtual void Draw();

	// コライダーの仮想関数をオーバーライド
	virtual void OnCollision() override;
	virtual MyEngine::Vector3 GetWorldPosition() override;

public:
	const MyEngine::WorldTransform& GetWorldTransform() const { return worldTransform_; }
	MyEngine::WorldTransform& GetWorldTransform() { return worldTransform_; }

	// 状態確認
	bool IsSpawning() const { return state_ == EnemyState::kSpawning; }
	bool IsAlive() const { return state_ == EnemyState::kAlive; }
	bool IsDying() const { return state_ == EnemyState::kDying; }
	bool IsDead() const { return state_ == EnemyState::kDead; }

	// 出現演出パラメータ設定
	void SetSpawnDelay(float delay) { spawnDelay_ = delay; }
	void SetWarningScale(float scale) { warningScale_ = scale; }
	float GetMaterializeProgress() const;

	// スコア付与済みフラグ
	bool HasGivenScore() const { return hasGivenScore_; }
	void SetScoreGiven(bool given) { hasGivenScore_ = given; }

	// 弾による撃破フラグ
	bool IsKilledByPlayerBullet() const { return isKilledByPlayerBullet_; }
	void SetKilledByPlayerBullet(bool killed) { isKilledByPlayerBullet_ = killed; }

	// スコア値取得
	virtual int GetScore() const;

	// カウンター構え中かどうか
	virtual bool IsCountering() const { return false; }

	// カウンター発動時のリアクション（弾が跳ね返されたときに呼ばれる）
	virtual void OnCounterTriggered(const MyEngine::Vector3& bulletPos) { (void)bulletPos; }

	// 跳ね返し弾・攻撃弾の生成リクエストを1件取り出す（あれば true を返し outOrigin / outSpeed に格納）
	virtual bool ConsumeCounterShotRequest(MyEngine::Vector3& outOrigin, float& outSpeed) {
		(void)outOrigin;
		(void)outSpeed;
		return false;
	}

protected:
	// 出現演出（警告 ➔ 徐々に生成）の更新・描画
	void InitializeWarningMarker();
	virtual void UpdateSpawn();
	virtual void UpdateSpawnVisuals(float materializeProgress, float dt);
	virtual void DrawSpawningBody(float materializeProgress);
	virtual void OnSpawnComplete();
	void DrawWarningMarker();

	// 死亡演出（グリッチ・パーティクル）の更新
	virtual void UpdateDeath();

protected:
	// ワールド変換データ
	MyEngine::WorldTransform worldTransform_;

	// モデル（互換性維持用・描画はワイヤーフレームを使用）
	MyEngine::Object3d* model_ = nullptr;

	// 本体ワイヤーフレーム（黒面塗りつぶし＋ネオンエッジ）
	std::unique_ptr<MyEngine::WireframeObject> wireframeBody_;
	MyEngine::Vector4 wireframeColor_ = { 1.0f, 0.25f, 0.35f, 1.0f };

	// カメラ
	MyEngine::Camera* camera_ = nullptr;

	// 状態
	EnemyState state_ = EnemyState::kSpawning;
	bool hasGivenScore_ = false;
	bool isKilledByPlayerBullet_ = false;

	// 出現演出用（警告マーカー ➔ 漸進マテリアライズ）
	float spawnTimer_ = 0.0f;
	float spawnDelay_ = 0.0f;
	float warningScale_ = 1.0f;
	bool isSpawnScaleCaptured_ = false;
	static constexpr float kSpawnWarningDuration = 0.55f;     // 警告マーカー表示時間（秒）
	static constexpr float kSpawnMaterializeDuration = 0.50f; // 徐々に敵が生成される時間（秒）

	std::unique_ptr<MyEngine::WireframeObject> warningTriangle_;    // 警告トライアングル枠＋半透明赤塗りつぶし
	std::unique_ptr<MyEngine::WireframeObject> warningExclamation_; // 中央の警告「！」マーク
	std::unique_ptr<MyEngine::WireframeObject> warningRing_;        // 外周の収束ターゲットリング
	bool isWarningVisible_ = false;

	// 死亡演出用
	float deathTimer_ = 0.0f;
	static constexpr float kDeathDuration = 0.35f;
	MyEngine::Vector3 deathBasePos_ = {};
	MyEngine::Vector3 baseScale_ = {1.0f, 1.0f, 1.0f};
	int glitchFrameCount_ = 0;
};



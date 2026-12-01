#pragma once

#include <memory>
#include <Vector3.h>
#include <Vector4.h>

#include "WorldTransform.h"
#include "Collider.h"

class Object3d;
class Camera;
class WireframeObject;

class EnemyBase : public Collider {
public:
	enum class EnemyState {
		kAlive, // 通常生存（行動中・当たり判定あり）
		kDying, // 死亡演出中（グリッチ中・当たり判定なし）
		kDead,  // 死亡完了（破棄待ち）
	};

public:
	EnemyBase();
	virtual ~EnemyBase();

	virtual void Initialize(Object3d* model, Camera* camera, const Vector3& pos);
	virtual void Update();
	virtual void Draw();

	// コライダーの仮想関数をオーバーライド
	virtual void OnCollision() override;
	virtual Vector3 GetWorldPosition() override;

public:
	const WorldTransform& GetWorldTransform() const { return worldTransform_; }
	WorldTransform& GetWorldTransform() { return worldTransform_; }

	// 状態確認
	bool IsAlive() const { return state_ == EnemyState::kAlive; }
	bool IsDying() const { return state_ == EnemyState::kDying; }
	bool IsDead() const { return state_ == EnemyState::kDead; }

	// スコア付与済みフラグ
	bool HasGivenScore() const { return hasGivenScore_; }
	void SetScoreGiven(bool given) { hasGivenScore_ = given; }

	// 弾による撃破フラグ
	bool IsKilledByPlayerBullet() const { return isKilledByPlayerBullet_; }
	void SetKilledByPlayerBullet(bool killed) { isKilledByPlayerBullet_ = killed; }

	// スコア値取得
	virtual int GetScore() const { return 100; }

	// カウンター構え中かどうか
	virtual bool IsCountering() const { return false; }

	// カウンター発動時のリアクション（弾が跳ね返されたときに呼ばれる）
	virtual void OnCounterTriggered(const Vector3& bulletPos) { (void)bulletPos; }

	// 跳ね返し弾・攻撃弾の生成リクエストを1件取り出す（あれば true を返し outOrigin / outSpeed に格納）
	virtual bool ConsumeCounterShotRequest(Vector3& outOrigin, float& outSpeed) {
		(void)outOrigin;
		(void)outSpeed;
		return false;
	}

protected:
	// 死亡演出（グリッチ・パーティクル）の更新
	virtual void UpdateDeath();

protected:
	// ワールド変換データ
	WorldTransform worldTransform_;

	// モデル（互換性維持用・描画はワイヤーフレームを使用）
	Object3d* model_ = nullptr;

	// 本体ワイヤーフレーム（黒面塗りつぶし＋ネオンエッジ）
	std::unique_ptr<WireframeObject> wireframeBody_;
	Vector4 wireframeColor_ = { 1.0f, 0.25f, 0.35f, 1.0f };

	// カメラ
	Camera* camera_ = nullptr;

	// 状態
	EnemyState state_ = EnemyState::kAlive;
	bool hasGivenScore_ = false;
	bool isKilledByPlayerBullet_ = false;

	// 死亡演出用
	float deathTimer_ = 0.0f;
	static constexpr float kDeathDuration = 0.35f;
	Vector3 deathBasePos_ = {};
	Vector3 baseScale_ = {1.0f, 1.0f, 1.0f};
	int glitchFrameCount_ = 0;
};



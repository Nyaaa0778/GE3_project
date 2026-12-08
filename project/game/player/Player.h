#pragma once

#include <memory>
#include <vector>
#include <list>

#include <Vector2.h>
#include <Vector3.h>
#include <WorldTransform.h>

#include "Collider.h"
#include "Reticle.h"
#include "ObjectPool.h"
#include "NormalPlayerBullet.h"
#include "HomingPlayerBullet.h"

namespace MyEngine {
	class Camera;
	class Primitive;
	class Sprite;
	class WireframeObject;
}

class LockOn;
class IPlayerState;

class EnemyBase;

class Player : public Collider {
public:

	Player();
	~Player();

	void Initialize(const MyEngine::Vector3& InitialPos, MyEngine::Camera* camera);
	
	void Update(const std::list<EnemyBase*>& enemies);
	
	// アニメーション・トランスフォームのみ更新（クリア演出用）
	void UpdateAnimationOnly();
	
	void Draw();

	// コライダーの仮想関数をオーバーライド
	void OnCollision() override;
	MyEngine::Vector3 GetWorldPosition() override;

	/// <summary>
	/// ステートチェンジ
	/// </summary>
	void ChangeState(std::unique_ptr<IPlayerState> newState);

public:
	const MyEngine::WorldTransform* GetWorldTransform() const { return &worldTransform_; }
	MyEngine::WorldTransform* GetWorldTransform() { return &worldTransform_; }

	const MyEngine::Matrix4x4& GetReticleMatWorld() const { return reticle_->GetMatWorld(); }
	MyEngine::Vector2 GetReticle2DPosition() const { return reticle_->Get2DPosition(); }
	bool GetIsReticleHit() const { return isReticleHit_; }
	Reticle* GetReticle() const { return reticle_.get(); }

	void SetParent(const MyEngine::WorldTransform* parent) { worldTransform_.parent = parent; }

	//ロックオンをセット
	void SetLockOn(LockOn* lockOn) { lockOn_ = lockOn; }

	// 照準の表示・非表示（開始前演出やクリア時などは非表示にする）
	void SetReticleVisible(bool visible) { isReticleVisible_ = visible; }
	bool IsReticleVisible() const { return isReticleVisible_; }

	// ロックオン（ホーミング）モードのゲッター・セッター（デフォルトは通常弾なのでfalse）
	bool GetIsLockOnMode() const { return isLockOnMode_; }
	void SetIsLockOnMode(bool mode) { isLockOnMode_ = mode; }
	bool WasWeaponModeChanged() const { return wasWeaponModeChanged_; }

	// 弾リストのゲッター
	const std::list<IPlayerBullet*>& GetBullets() const { return bullets_; }

	// Dissolveをセット
	void SetDissolveEnable(bool useDissolve) { useDissolve_ = useDissolve; }
	void SetDissolveThreshold(float dissolveThreshold) { dissolveThreshold_ = dissolveThreshold; }
	float GetDissolveThreshold() const { return dissolveThreshold_; }
	float GetDissolveDuration() const { return dissolveDuration_; }

	// マテリアライズ（出現形成演出）制御 (0.0f: 完全未形成 〜 1.0f: 完全形成)
	void SetMaterializeProgress(float progress) { materializeProgress_ = progress; }
	float GetMaterializeProgress() const { return materializeProgress_; }

	// HPのゲッター・セッター
	float GetHP() const { return hp_; }
	float GetMaxHP() const { return initialHp_; }
	void SetHP(float hp) { hp_ = hp; }

	// ホーミング弾残弾システム
	int GetHomingAmmo() const { return homingAmmo_; }
	int GetMaxHomingAmmo() const { return maxHomingAmmo_; }
	float GetHomingRechargeProgress() const {
		return (homingRechargeTime_ > 0.0f) ? (homingRechargeTimer_ / homingRechargeTime_) : 1.0f;
	}
	float GetHomingRemainingTime() const {
		if (homingAmmo_ >= maxHomingAmmo_) return 0.0f;
		return (std::max)(0.0f, homingRechargeTime_ - homingRechargeTimer_);
	}
	float GetHomingRechargeTime() const { return homingRechargeTime_; }
	void SetHomingRechargeTime(float time);

	// すでに飛行中のホーミング弾のターゲットになっているか
	bool IsTargetedByActiveHomingBullet(const EnemyBase* enemy) const;

	// オートプレイ（プレイ会用デモモード）
	bool IsAutoPlayEnabled() const;
	MyEngine::Vector2 GetMoveInput() const { return moveInput_; }

private:
	// ------------------------------------
	// 本体
	// ------------------------------------
	
	// トランスフォーム
	MyEngine::WorldTransform worldTransform_;

	// 3Dレティクルのワールド座標 - 自機のワールド座標
	MyEngine::Vector3 reticleWorldPos = {};

	// 現在のステート
	std::unique_ptr<IPlayerState> currentState_;

	// HP
	float hp_ = 100.0f;

	// 生存フラグ
	bool isAlive_ = true;
	bool isReticleHit_ = false;
	bool isReticleVisible_ = false; // 照準描画フラグ（プレイ開始前などはfalse）

	// ディゾルブ用パラメータ
	float dissolveThreshold_ = 0.0f;
	bool useDissolve_ = false;

	// マテリアライズ（出現形成演出）進行度 (0.0f: 未形成, 1.0f: 通常)
	float materializeProgress_ = 1.0f;

public:
	// 生存フラグのゲッター
	bool IsAlive() const { return isAlive_; }

	// 当たり判定の大きさ
	static constexpr MyEngine::Vector3 kCollisionSize = {1.0f, 1.0f, 1.0f};

	// ------------------------------------
	// 照準
	// ------------------------------------

	std::unique_ptr<Reticle> reticle_;

	// ------------------------------------
	// ロックオン
	// ------------------------------------

	LockOn* lockOn_ = nullptr;

	// ロックオン（ホーミング）モードかどうかのフラグ（デフォルトは通常弾なのでfalse）
	bool isLockOnMode_ = false;
	bool wasWeaponModeChanged_ = false;

	// ------------------------------------
	// カメラ
	// ------------------------------------

	MyEngine::Camera* camera_ = nullptr;

	// ------------------------------------
	// 弾
	// ------------------------------------

	std::list<IPlayerBullet*> bullets_;

	MyEngine::ObjectPool<NormalPlayerBullet> normalBulletPool_;
	MyEngine::ObjectPool<HomingPlayerBullet> homingBulletPool_;

	static constexpr size_t kMaxBullets = 50;

	MyEngine::Vector3 bulletVelocity_ = {0.0f, 0.0f, 0.0f};
	float bulletSpeed_ = 7.0f;

	float cooldownDuration_ = 0.1f;
	float cooldownTimer_ = 0.0f;

	// ホーミング弾のリチャージシステム
	int maxHomingAmmo_ = 5;
	int homingAmmo_ = 5;
	float homingRechargeTime_ = 2.0f; // 1発回復するのに要する時間（秒）
	float homingRechargeTimer_ = 0.0f;

	// 調整パラメータ（GlobalVariables同期用）
	float initialHp_ = 100.0f;
	float damagePerHit_ = 100.0f;
	float dissolveDuration_ = 1.5f;
	float collisionRadius_ = 0.5f;

	void RegisterGlobalVariables();
	void ApplyGlobalVariables();

	// 前フレームのワールド座標（速度計算用）
	MyEngine::Vector3 prevWorldPos_ = { 0.0f, 0.0f, 0.0f };

private:

	/// <summary>
	/// 照準の更新
	/// </summary>
	void UpdateReticle();

	/// <summary>
	/// 弾の更新
	/// </summary>
	void UpdateBullet(const std::list<EnemyBase*>& enemies);

	/// <summary>
	/// 攻撃処理
	/// </summary>
	void Attack();

	/// <summary>
	/// 移動入力の更新（オートプレイ時は自動軌道生成、通常時はキーボード入力）
	/// </summary>
	void UpdateMoveInput(float deltaTime, const std::list<EnemyBase*>& enemies);

	// オートプレイ用パラメータ
	MyEngine::Vector2 moveInput_ = { 0.0f, 0.0f };
	float autoMoveTime_ = 0.0f;
	float autoWeaponSwitchTimer_ = 0.0f;
	float autoHomingWaitTimer_ = 0.0f;

	// ------------------------------------
	// 数式制御多面体ビジュアル専用関数
	// ------------------------------------
	void InitializeGeometricVisual();
	void UpdateGeometricVisual(float deltaTime);
	void DrawGeometricVisual();

	// 幾何学多面体パーツ（数式描画プレイヤー）
	// 外殻：正二十面体 (Icosahedron)
	std::unique_ptr<MyEngine::WireframeObject> outerShell_;
	// 中間層：正十二面体 (Dodecahedron)
	std::unique_ptr<MyEngine::WireframeObject> middleShell_;
	// ジャイロリング
	std::unique_ptr<MyEngine::WireframeObject> gyroRingX_;
	std::unique_ptr<MyEngine::WireframeObject> gyroRingY_;
	// 内側中心核（高輝度当たり判定ビーコン）
	std::unique_ptr<MyEngine::WireframeObject> centerCore_;
	// 内側偏心公転光核：シアン光
	std::unique_ptr<MyEngine::WireframeObject> cyanCore_;
	// 内側偏心公転光核：マゼンタ光
	std::unique_ptr<MyEngine::WireframeObject> magentaCore_;
	// 前方幾何学ポインター（進行方向・照準用）
	std::unique_ptr<MyEngine::WireframeObject> forwardPointer_;

	// 各パーツの回転・アニメーション用パラメータ
	MyEngine::Vector3 outerRotation_ = {0.0f, 0.0f, 0.0f};
	MyEngine::Vector3 middleRotation_ = {0.0f, 0.0f, 0.0f};
	MyEngine::Vector3 gyroRotationX_ = {0.0f, 0.0f, 0.0f};
	MyEngine::Vector3 gyroRotationY_ = {0.0f, 0.0f, 0.0f};
	MyEngine::Vector3 centerCoreRotation_ = {0.0f, 0.0f, 0.0f};

	// 操作追従バンク・ティルト角
	MyEngine::Vector3 currentTilt_ = {0.0f, 0.0f, 0.0f};
	MyEngine::Vector3 targetTilt_ = {0.0f, 0.0f, 0.0f};

	// 移動入力・スラスター＆ダッシュエフェクト用パラメータ
	MyEngine::Vector3 lastMoveInput_ = { 0.0f, 0.0f, 0.0f };
	float moveInputLength_ = 0.0f;
	float dashTimer_ = 0.0f;
	bool isDashing_ = false;
	float thrusterTimer_ = 0.0f;

	void UpdateThrusterEffects(float deltaTime);

	// ビジュアル用経過時間タイマー
	float visualTime_ = 0.0f;

	// 空間浮遊塵（Space Dust）スピード演出
	float spaceDustTimer_ = 0.0f;
	void UpdateSpaceDust(float deltaTime);
};


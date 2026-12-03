#include "HomingPlayerBullet.h"

#include <MathUtility.h>
#include <MyEngine.h>
#include "EnemyBase.h"
#include "Random.h"
#include "Easing.h"

#include <numbers>
#include <cmath>
#include <algorithm>

using namespace MyEngine;

using namespace MathUtility;

namespace {
	constexpr float kMinVectorLength = 0.001f;
	constexpr float kFallbackTargetDistance = 100.0f;
	constexpr float kArcWidthDistRatio = 0.2f;
	constexpr float kMinArcWidth = 2.5f;
	constexpr float kMaxArcWidth = 7.0f;
	constexpr float kArcWidthJitterMin = 0.9f;
	constexpr float kArcWidthJitterMax = 1.1f;
	constexpr float kBaseFlightSpeed = 140.0f;
	constexpr float kMinFlightDuration = 0.25f;
	constexpr float kMaxFlightDuration = 0.6f;
	constexpr float kDefaultCollisionRadius = 0.8f;

	constexpr float kReflectCurveFactor = 0.22f;
	constexpr float kReflectMinTurnDist = 1.5f;
	constexpr float kReflectTurnRate = 3.5f;
	constexpr float kTrailStepDist = 0.25f;
	constexpr int kMinTrailSteps = 1;
	constexpr int kMaxReflectTrailSteps = 16;

	constexpr Vector4 kReflectedTrailColor = { 1.0f, 0.04f, 0.06f, 1.0f };
	constexpr Vector3 kReflectedTrailScale = { 0.72f, 0.72f, 0.72f };
	constexpr float kReflectedTrailLifeTime = 0.13f;
	constexpr Vector4 kReflectedCoreColor = { 1.0f, 0.22f, 0.18f, 1.0f };
	constexpr Vector3 kReflectedCoreScale = { 0.98f, 0.98f, 0.98f };
	constexpr float kReflectedCoreLifeTime = 0.08f;

	constexpr float kBezierMidRatio = 0.5f;
	constexpr float kDirectHitDistance = 2.5f;
	constexpr Vector4 kHitParticleColor = { 1.0f, 0.4f, 0.9f, 1.0f };
	constexpr Vector3 kHitParticleScale = { 1.2f, 1.2f, 1.2f };
	constexpr float kHitParticleLifeTime = 0.15f;
	constexpr uint32_t kHitParticleCount = 6;

	constexpr Vector4 kHomingTrailColor = { 1.0f, 0.3f, 0.85f, 1.0f };
	constexpr Vector3 kHomingTrailScale = { 0.45f, 0.45f, 0.45f };
	constexpr float kHomingTrailLifeTime = 0.08f;
	constexpr Vector4 kHomingCoreColor = { 1.0f, 0.85f, 0.95f, 1.0f };
	constexpr Vector3 kHomingCoreScale = { 0.65f, 0.65f, 0.65f };
	constexpr float kHomingCoreLifeTime = 0.05f;
}

void HomingPlayerBullet::Initialize(const PlayerBulletParam& param) {
	if (!model_) {
		model_ = std::make_unique<Object3d>();
		model_->Initialize("sphere");
	}
	model_->SetCamera(param.camera);

	worldTransform_.Initialize();
	worldTransform_.translation = param.position;
	worldTransform_.scale = {0.0f, 0.0f, 0.0f};
	worldTransform_.UpdateMatrix();

	startPos_ = param.position;
	prevWorldPos_ = param.position;
	target_ = param.target;
	if (target_ && target_->IsAlive()) {
		targetPos_ = target_->GetWorldPosition();
	} else {
		target_ = nullptr;
		Vector3 forward = Normalize(param.velocity);
		if (Length(forward) < kMinVectorLength) {
			forward = { 0.0f, 0.0f, 1.0f };
		}
		targetPos_ = param.position + forward * kFallbackTargetDistance;
	}

	Vector3 toTarget = targetPos_ - startPos_;
	float dist = Length(toTarget);
	if (dist > kMinVectorLength) {
		forwardDir_ = Normalize(toTarget);
	} else {
		forwardDir_ = { 0.0f, 0.0f, 1.0f };
	}

	// カメラから画面横方向（サイド方向）を取得して左右への弧の向きにする
	if (param.camera) {
		Matrix4x4 matView = param.camera->GetViewMatrix();
		Matrix4x4 matViewInv = MakeInverseMatrix(matView);
		sideDir_ = Normalize(Vector3(matViewInv.m[0][0], matViewInv.m[0][1], matViewInv.m[0][2]));
	} else {
		sideDir_ = { 1.0f, 0.0f, 0.0f };
	}

	// 左右ランダムに弧を描く符号（+1 または -1）
	curveSignX_ = (Random::RangeFloat(0.0f, 1.0f) > 0.5f) ? 1.0f : -1.0f;

	// 距離に応じて弧の幅を動的に設定
	arcWidth_ = std::clamp(dist * kArcWidthDistRatio, kMinArcWidth, kMaxArcWidth) * Random::RangeFloat(kArcWidthJitterMin, kArcWidthJitterMax);

	// 進行速度（高速に射出して自機より常に前方を先行）
	float duration = std::clamp(dist / kBaseFlightSpeed, kMinFlightDuration, kMaxFlightDuration);
	progress_ = 0.0f;
	progressSpeed_ = 1.0f / duration;

	// コライダーの初期設定 (球)
	float collisionRadius = GlobalVariables::GetInstance()->GetFloatValue("Player", "HomingCollisionRadius", kDefaultCollisionRadius);
	SetShape(ColliderShape::kSphere);
	SetSphere({ collisionRadius });

	hasArrived_ = false;
	isDead_ = false;
	isReflected_ = false;
	isPendingReflect_ = false;
	reflectElapsed_ = 0.0f;
}

void HomingPlayerBullet::Reflect(const Vector3& reflectPos, const Vector3& targetPos, float speed) {
	// 基底クラスの反射初期化（赤色の敵攻撃弾へ転換）
	IPlayerBullet::Reflect(reflectPos, targetPos, speed);

	// 敵へのロックオン参照を完全に解除（再ロックオン可能にする）
	target_ = nullptr;
	hasArrived_ = false;

	// 追尾弾の反射パラメータを初期化（少し弧を描きながらプレイヤーへ向かう）
	reflectTargetPos_ = targetPos;
	reflectSpeed_ = speed;
	reflectElapsed_ = 0.0f;

	Vector3 toPlayer = targetPos - reflectPos;
	if (Length(toPlayer) > kMinVectorLength) {
		Vector3 dir = Normalize(toPlayer) + sideDir_ * (curveSignX_ * kReflectCurveFactor);
		velocity_ = Normalize(dir) * speed;
	}
}

void HomingPlayerBullet::Update(const std::list<EnemyBase*>& enemies) {
	if (isDead_) {
		return;
	}

	float dt = TimeManager::GetInstance()->GetDeltaTime();

	// 跳ね返されて敵の攻撃弾になっている場合は、赤色トレイルでプレイヤーへ緩追尾しながら返ってくる
	if (isReflected_) {
		prevWorldPos_ = worldTransform_.translation;
		reflectElapsed_ += dt;

		// 反射直後の一定時間のみ、プレイヤーの最新位置へ緩やかに旋回追尾（避けられる程度）
		float reflectDuration = GlobalVariables::GetInstance()->GetFloatValue("Player", "HomingReflectDuration", kReflectHomingDuration);
		if (reflectElapsed_ < reflectDuration) {
			Vector3 toPlayer = reflectTargetPos_ - worldTransform_.translation;
			float distToPlayer = Length(toPlayer);
			if (distToPlayer > kReflectMinTurnDist && Length(velocity_) > kMinVectorLength) {
				Vector3 desiredDir = Normalize(toPlayer);
				Vector3 currentDir = Normalize(velocity_);
				float turnRate = (std::min)(1.0f, dt * kReflectTurnRate);
				Vector3 newDir = Normalize(currentDir + (desiredDir - currentDir) * turnRate);
				velocity_ = newDir * reflectSpeed_;
			}
		}

		worldTransform_.translation += velocity_ * dt;
		worldTransform_.UpdateMatrix();
		model_->Update(&worldTransform_);

		Vector3 startStep = prevWorldPos_;
		Vector3 endStep = worldTransform_.translation;
		Vector3 diff = endStep - startStep;
		float totalDist = Length(diff);
		int numSteps = static_cast<int>(totalDist / kTrailStepDist);
		if (numSteps < kMinTrailSteps) numSteps = kMinTrailSteps;
		if (numSteps > kMaxReflectTrailSteps) numSteps = kMaxReflectTrailSteps;

		for (int i = 0; i < numSteps; ++i) {
			float t = static_cast<float>(i) / static_cast<float>(numSteps);
			Vector3 trailPos = startStep + diff * t;
			ParticleManager::GetInstance()->Emit("BulletTrail", trailPos, {0.0f, 0.0f, 0.0f}, kReflectedTrailColor, kReflectedTrailScale, kReflectedTrailLifeTime, 1);
		}
		ParticleManager::GetInstance()->Emit("BulletTrail", endStep, {0.0f, 0.0f, 0.0f}, kReflectedCoreColor, kReflectedCoreScale, kReflectedCoreLifeTime, 1);

		deathTimer_ -= dt;
		if (deathTimer_ <= 0.0f) {
			isDead_ = true;
		}
		return;
	}

	// 反射ターゲット確定待ち中は移動を止めて GamePlayScene での Reflect() を待つ
	if (isPendingReflect_) {
		return;
	}

	// 移動前のワールド座標を保存
	prevWorldPos_ = worldTransform_.translation;

	// ターゲットの生存確認
	if (target_) {
		auto it = std::find(enemies.begin(), enemies.end(), target_);
		if (it == enemies.end() || !target_->IsAlive()) {
			target_ = nullptr;
		} else {
			// 生存していればターゲットの最新座標を取得
			targetPos_ = target_->GetWorldPosition();
		}
	}

	progress_ += progressSpeed_ * dt;

	// 2次ベジェ曲線を用いた前方射出＋サイドカーブ軌道
	// P0: 自機位置（発射点）
	// P1: 自機の前方斜め外側に配置した制御点（必ず自機より前方へ射出される）
	// P2: ターゲット位置
	float dist = Length(targetPos_ - startPos_);
	Vector3 P0 = startPos_;
	Vector3 P1 = startPos_ + forwardDir_ * (dist * kBezierMidRatio) + sideDir_ * (arcWidth_ * curveSignX_);
	Vector3 P2 = targetPos_;

	// EaseIn を適用して、最初は緩やかに外側へ広がり、後半で敵へ向かって加速
	float u = Easing::EaseInQuad(std::clamp(progress_, 0.0f, 1.0f));

	float oneMinusU = 1.0f - u;
	Vector3 newPos = P0 * (oneMinusU * oneMinusU) + P1 * (2.0f * oneMinusU * u) + P2 * (u * u);

	// --- 確実なヒット判定 ---
	if (target_ && target_->IsAlive()) {
		Vector3 currentEnemyPos = target_->GetWorldPosition();
		float distToEnemy = Length(newPos - currentEnemyPos);

		// 進行完了 または 敵と十分接近した場合、直撃確定
		if (progress_ >= 1.0f || distToEnemy <= kDirectHitDistance) {
			worldTransform_.translation = currentEnemyPos;
			worldTransform_.UpdateMatrix();
			model_->Update(&worldTransform_);

			// 命中処理を実行
			if (target_->IsCountering()) {
				// カウンター構え中：ピンク着弾エフェクトは出さず、赤色の敵攻撃弾として跳ね返す準備をする
				target_->OnCounterTriggered(currentEnemyPos);
				isPendingReflect_ = true;
				target_ = nullptr;
			} else {
				// 通常着弾エフェクト用のパーティクル生成
				ParticleManager::GetInstance()->Emit("BulletTrail", currentEnemyPos, {0.0f, 0.0f, 0.0f}, kHitParticleColor, kHitParticleScale, kHitParticleLifeTime, kHitParticleCount);

				OnCollision();
				target_->OnCollision();
				target_->SetKilledByPlayerBullet(true);
			}
			return;
		}
	} else {
		// ターゲットが既に死亡または不在で、軌道終点に達した場合は消滅
		if (progress_ >= 1.0f) {
			isDead_ = true;
			return;
		}
	}

	worldTransform_.translation = newPos;
	worldTransform_.UpdateMatrix();
	model_->Update(&worldTransform_);

	// 光の軌道（パーティクルのトレイル）を生成
	Vector3 startStep = prevWorldPos_;
	Vector3 endStep = worldTransform_.translation;
	Vector3 diff = endStep - startStep;
	float totalDist = Length(diff);
	int numSteps = static_cast<int>(totalDist / kTrailStepDist);
	if (numSteps < kMinTrailSteps) {
		numSteps = kMinTrailSteps;
	}

	for (int i = 0; i < numSteps; ++i) {
		float t = static_cast<float>(i) / static_cast<float>(numSteps);
		Vector3 trailPos = startStep + diff * t;
		ParticleManager::GetInstance()->Emit("BulletTrail", trailPos, {0.0f, 0.0f, 0.0f}, kHomingTrailColor, kHomingTrailScale, kHomingTrailLifeTime, 1);
	}

	// 弾頭のコア（ピンクがかった白い高輝度パーティクル）
	ParticleManager::GetInstance()->Emit("BulletTrail", endStep, {0.0f, 0.0f, 0.0f}, kHomingCoreColor, kHomingCoreScale, kHomingCoreLifeTime, 1);
}

#include "NormalPlayerBullet.h"

#include <cassert>

#include <MyEngine.h>
#include <MathUtility.h>

using namespace MyEngine;

using namespace MathUtility;

namespace {
	constexpr float kColliderRadius = 0.2f;
	constexpr float kTrailStepDist = 0.25f;
	constexpr int kMinTrailSteps = 1;
	constexpr int kMaxTrailSteps = 16;
	constexpr Vector4 kReflectedTrailColor = { 1.0f, 0.04f, 0.06f, 1.0f };
	constexpr Vector4 kNormalTrailColor = { 0.2f, 0.75f, 1.0f, 1.0f };
	constexpr Vector3 kReflectedTrailScale = { 0.65f, 0.65f, 0.65f };
	constexpr Vector3 kNormalTrailScale = { 0.45f, 0.45f, 0.45f };
	constexpr float kReflectedTrailLifeTime = 0.11f;
	constexpr float kNormalTrailLifeTime = 0.07f;
	constexpr Vector4 kReflectedCoreColor = { 1.0f, 0.22f, 0.18f, 1.0f };
	constexpr Vector4 kNormalCoreColor = { 0.8f, 0.95f, 1.0f, 1.0f };
	constexpr Vector3 kReflectedCoreScale = { 0.90f, 0.90f, 0.90f };
	constexpr Vector3 kNormalCoreScale = { 0.65f, 0.65f, 0.65f };
	constexpr float kReflectedCoreLifeTime = 0.07f;
	constexpr float kNormalCoreLifeTime = 0.05f;
}

void NormalPlayerBullet::Initialize(const PlayerBulletParam& param) {
	if (!model_) {
		model_ = std::make_unique<Object3d>();
		model_->Initialize("sphere");
	}
	model_->SetCamera(param.camera);

	worldTransform_.Initialize();
	worldTransform_.translation = param.position;
	worldTransform_.scale = {0.0f, 0.0f, 0.0f};
	worldTransform_.UpdateMatrix();
	velocity_ = param.velocity;

	// コライダーの初期設定 (球)
	SetShape(ColliderShape::kSphere);
	SetSphere({ kColliderRadius });

	prevWorldPos_ = param.position;
	deathTimer_ = kLifeTime;
	isDead_ = false;
	isReflected_ = false;
	isPendingReflect_ = false;
}

void NormalPlayerBullet::Update(const std::list<EnemyBase*>& enemies) {
	(void)enemies; // 未使用警告防止

	float dt = TimeManager::GetInstance()->GetDeltaTime();

	// 移動前のワールド座標を保存
	prevWorldPos_ = worldTransform_.translation;

	if (isReflected_) {
		// 跳ね返された弾（敵の攻撃扱い）：dtベースでプレイヤー方向へ直進
		worldTransform_.translation += velocity_ * dt;
	} else {
		worldTransform_.translation += velocity_;
	}
	worldTransform_.UpdateMatrix();
	model_->Update(&worldTransform_);

	// 光の軌道（パーティクルのトレイル）を生成
	Vector3 startPos = prevWorldPos_;
	Vector3 endPos = worldTransform_.translation;
	Vector3 diff = endPos - startPos;
	float totalDist = Length(diff);
	int numSteps = static_cast<int>(totalDist / kTrailStepDist);
	if (numSteps < kMinTrailSteps) {
		numSteps = kMinTrailSteps;
	}
	if (numSteps > kMaxTrailSteps) {
		numSteps = kMaxTrailSteps;
	}

	// 跳ね返された弾は鮮やかな赤色、通常弾はシアン
	const Vector4& trailColor = isReflected_ ? kReflectedTrailColor : kNormalTrailColor;
	const Vector3& trailScale = isReflected_ ? kReflectedTrailScale : kNormalTrailScale;
	float trailLifeTime = isReflected_ ? kReflectedTrailLifeTime : kNormalTrailLifeTime;

	for (int i = 0; i < numSteps; ++i) {
		float t = static_cast<float>(i) / static_cast<float>(numSteps);
		Vector3 trailPos = startPos + diff * t;
		ParticleManager::GetInstance()->Emit("BulletTrail", trailPos, {0.0f, 0.0f, 0.0f}, trailColor, trailScale, trailLifeTime, 1);
	}

	// 弾頭のコア（跳ね返された弾は赤く光る高輝度コア）
	const Vector4& coreColor = isReflected_ ? kReflectedCoreColor : kNormalCoreColor;
	const Vector3& coreScale = isReflected_ ? kReflectedCoreScale : kNormalCoreScale;
	float coreLifeTime = isReflected_ ? kReflectedCoreLifeTime : kNormalCoreLifeTime;
	ParticleManager::GetInstance()->Emit("BulletTrail", endPos, {0.0f, 0.0f, 0.0f}, coreColor, coreScale, coreLifeTime, 1);

	if (!isDead_) {
		deathTimer_ -= dt;

		if (deathTimer_ <= 0.0f) {
			isDead_ = true;
		}
	}
}

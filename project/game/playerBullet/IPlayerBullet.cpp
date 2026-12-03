#include "IPlayerBullet.h"

#include <cassert>
#include <cmath>

#include <MyEngine.h>
#include <MathUtility.h>
#include <numbers>
#include "ParticleManager.h"

using namespace MyEngine;

using namespace MathUtility;

void IPlayerBullet::Draw() {
	model_->Draw(&worldTransform_);
}

void IPlayerBullet::OnCollision() {
	// 跳ね返された赤い敵弾がプレイヤーに命中した場合は赤いスパークを散らす
	if (isReflected_ && !isDead_) {
		Vector3 pos = worldTransform_.GetWorldPosition();
		for (int i = 0; i < 12; ++i) {
			float angle = (static_cast<float>(i) / 12.0f) * (2.0f * std::numbers::pi_v<float>);
			Vector3 vel = {
				std::cos(angle) * 5.0f,
				std::sin(angle) * 5.0f,
				-2.0f
			};
			Vector4 col = ((i % 2) == 0)
				? Vector4{ 1.0f, 0.05f, 0.08f, 1.0f }
				: Vector4{ 1.0f, 0.35f, 0.25f, 1.0f };
			ParticleManager::GetInstance()->Emit("CircleParticle", pos, vel, col, { 0.20f, 0.20f, 0.20f }, 0.30f, 1);
		}
	}

	// 弾が当たったら消滅フラグを立てる
	isDead_ = true;
}

void IPlayerBullet::Reflect(const Vector3& reflectPos, const Vector3& targetPos, float speed) {
	isReflected_ = true;
	isPendingReflect_ = false;
	isDead_ = false;

	worldTransform_.translation = reflectPos;
	worldTransform_.UpdateMatrix();
	prevWorldPos_ = reflectPos;

	Vector3 toTarget = targetPos - reflectPos;
	float dist = Length(toTarget);
	if (dist > 0.001f) {
		velocity_ = Normalize(toTarget) * speed;
	} else {
		velocity_ = { 0.0f, 0.0f, -speed };
	}

	// 敵の攻撃弾として当たりやすいサイズに調整し、寿命をリセット
	SetShape(ColliderShape::kSphere);
	SetSphere({ 0.45f });
	deathTimer_ = 3.5f;
}

Vector3 IPlayerBullet::GetWorldPosition() {
	return worldTransform_.GetWorldPosition();
}

Vector3 IPlayerBullet::GetPrevWorldPosition() {
	return prevWorldPos_;
}

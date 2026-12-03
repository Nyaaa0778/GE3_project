#include "CounterBullet.h"

#include <numbers>
#include <MyEngine.h>
#include <MathUtility.h>
#include "WireframeObject.h"
#include "ParticleManager.h"
#include "TimeManager.h"

using namespace MyEngine;

using namespace MathUtility;

namespace {
	constexpr float kTwoPi = 2.0f * std::numbers::pi_v<float>;
	constexpr float kMinDirectionLength = 0.001f;
	constexpr float kCoreRadius = 0.45f;
	constexpr float kRingRadius = 0.65f;
	constexpr int kRingSegments = 20;
	constexpr Vector4 kCoreColor = { 1.0f, 0.15f, 0.25f, 1.0f };
	constexpr Vector4 kRingColor = { 1.0f, 0.12f, 0.15f, 0.95f };
	constexpr float kCoreRotSpeedX = 9.0f;
	constexpr float kCoreRotSpeedY = 12.0f;
	constexpr float kRingRotSpeedZ = 10.0f;
	constexpr float kTrailStepDist = 0.3f;
	constexpr int kMinTrailSteps = 1;
	constexpr int kMaxTrailSteps = 12;
	constexpr Vector4 kTrailColor = { 1.0f, 0.12f, 0.25f, 1.0f };
	constexpr Vector3 kTrailScale = { 0.55f, 0.55f, 0.55f };
	constexpr float kTrailLifeTime = 0.10f;
	constexpr Vector4 kHeadColor = { 1.0f, 0.22f, 0.18f, 1.0f };
	constexpr Vector3 kHeadScale = { 0.75f, 0.75f, 0.75f };
	constexpr float kHeadLifeTime = 0.07f;
	constexpr int kImpactSparkCount = 12;
	constexpr float kImpactSparkSpeedXY = 5.0f;
	constexpr float kImpactSparkSpeedZ = -2.0f;
	constexpr Vector4 kImpactSparkColorA = { 1.0f, 0.15f, 0.25f, 1.0f };
	constexpr Vector4 kImpactSparkColorB = { 1.0f, 0.85f, 0.25f, 1.0f };
	constexpr Vector3 kImpactSparkScale = { 0.18f, 0.18f, 0.18f };
	constexpr float kImpactSparkLifeTime = 0.30f;
}

CounterBullet::CounterBullet() = default;
CounterBullet::~CounterBullet() = default;

void CounterBullet::Initialize(Camera* camera, const Vector3& startPos, const Vector3& targetPos, float speed) {
	worldTransform_.Initialize();
	worldTransform_.translation = startPos;
	worldTransform_.UpdateMatrix();
	prevWorldPos_ = startPos;

	Vector3 toTarget = targetPos - startPos;
	float dist = Length(toTarget);
	if (dist > kMinDirectionLength) {
		velocity_ = Normalize(toTarget) * speed;
	} else {
		velocity_ = { 0.0f, 0.0f, -speed };
	}

	// コライダー設定（球・CCD対応）
	SetShape(ColliderShape::kSphere);
	SetSphere({ kColliderRadius });

	// 反射弾ビジュアル：高輝度クリムゾンレッドの正八面体コア
	coreWireframe_ = std::make_unique<WireframeObject>();
	coreWireframe_->Initialize();
	coreWireframe_->CreateOctahedron(kCoreRadius);
	coreWireframe_->SetCamera(camera);
	coreWireframe_->SetColor(kCoreColor);
	coreWireframe_->GetWorldTransform().parent = &worldTransform_;

	// 周囲の警告リング（鮮やかな赤）
	ringWireframe_ = std::make_unique<WireframeObject>();
	ringWireframe_->Initialize();
	ringWireframe_->CreateRing(kRingRadius, kRingSegments, 0);
	ringWireframe_->SetCamera(camera);
	ringWireframe_->SetColor(kRingColor);
	ringWireframe_->GetWorldTransform().parent = &worldTransform_;

	lifeTimer_ = kLifeTime;
	isDead_ = false;
}

void CounterBullet::Update() {
	if (isDead_) {
		return;
	}

	float dt = TimeManager::GetInstance()->GetDeltaTime();

	// 移動前のワールド座標を保存（CCD用）
	prevWorldPos_ = worldTransform_.translation;

	// 移動
	worldTransform_.translation += velocity_ * dt;
	worldTransform_.UpdateMatrix();

	// ワイヤーフレームを高速回転させて危険感を演出
	if (coreWireframe_) {
		Vector3 rot = coreWireframe_->GetWorldTransform().rotation;
		rot.x += kCoreRotSpeedX * dt;
		rot.y += kCoreRotSpeedY * dt;
		coreWireframe_->SetRotation(rot);
		coreWireframe_->Update();
	}
	if (ringWireframe_) {
		Vector3 rot = ringWireframe_->GetWorldTransform().rotation;
		rot.z -= kRingRotSpeedZ * dt;
		ringWireframe_->SetRotation(rot);
		ringWireframe_->Update();
	}

	// 危険色の軌跡（クリムゾン＆オレンジのトレイル）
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

	for (int i = 0; i < numSteps; ++i) {
		float t = static_cast<float>(i) / static_cast<float>(numSteps);
		Vector3 trailPos = startPos + diff * t;
		ParticleManager::GetInstance()->Emit("BulletTrail", trailPos, { 0.0f, 0.0f, 0.0f }, kTrailColor, kTrailScale, kTrailLifeTime, 1);
	}

	// 弾頭の高輝度レッドコア
	ParticleManager::GetInstance()->Emit("BulletTrail", endPos, { 0.0f, 0.0f, 0.0f }, kHeadColor, kHeadScale, kHeadLifeTime, 1);

	// 寿命管理
	lifeTimer_ -= dt;
	if (lifeTimer_ <= 0.0f) {
		isDead_ = true;
	}
}

void CounterBullet::Draw() {
	if (isDead_) {
		return;
	}

	if (coreWireframe_) {
		coreWireframe_->Draw();
	}
	if (ringWireframe_) {
		ringWireframe_->Draw();
	}
}

void CounterBullet::OnCollision() {
	if (isDead_) {
		return;
	}
	isDead_ = true;

	// 着弾時の赤いスパーク演出
	Vector3 pos = worldTransform_.GetWorldPosition();
	for (int i = 0; i < kImpactSparkCount; ++i) {
		float angle = (static_cast<float>(i) / static_cast<float>(kImpactSparkCount)) * kTwoPi;
		Vector3 vel = {
			std::cos(angle) * kImpactSparkSpeedXY,
			std::sin(angle) * kImpactSparkSpeedXY,
			kImpactSparkSpeedZ
		};
		Vector4 col = ((i % 2) == 0) ? kImpactSparkColorA : kImpactSparkColorB;
		ParticleManager::GetInstance()->Emit("CircleParticle", pos, vel, col, kImpactSparkScale, kImpactSparkLifeTime, 1);
	}
}

Vector3 CounterBullet::GetWorldPosition() {
	return worldTransform_.GetWorldPosition();
}

Vector3 CounterBullet::GetPrevWorldPosition() {
	return prevWorldPos_;
}

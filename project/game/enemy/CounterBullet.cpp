#include "CounterBullet.h"

#include <MyEngine.h>
#include <MathUtility.h>
#include "WireframeObject.h"
#include "ParticleManager.h"
#include "TimeManager.h"

using namespace MathUtility;

CounterBullet::CounterBullet() = default;
CounterBullet::~CounterBullet() = default;

void CounterBullet::Initialize(Camera* camera, const Vector3& startPos, const Vector3& targetPos, float speed) {
	worldTransform_.Initialize();
	worldTransform_.translation = startPos;
	worldTransform_.UpdateMatrix();
	prevWorldPos_ = startPos;

	Vector3 toTarget = targetPos - startPos;
	float dist = Length(toTarget);
	if (dist > 0.001f) {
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
	coreWireframe_->CreateOctahedron(0.45f);
	coreWireframe_->SetCamera(camera);
	coreWireframe_->SetColor({ 1.0f, 0.15f, 0.25f, 1.0f });
	coreWireframe_->GetWorldTransform().parent = &worldTransform_;

	// 周囲の警告リング（鮮やかな赤）
	ringWireframe_ = std::make_unique<WireframeObject>();
	ringWireframe_->Initialize();
	ringWireframe_->CreateRing(0.65f, 20, 0);
	ringWireframe_->SetCamera(camera);
	ringWireframe_->SetColor({ 1.0f, 0.12f, 0.15f, 0.95f });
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
		rot.x += 9.0f * dt;
		rot.y += 12.0f * dt;
		coreWireframe_->SetRotation(rot);
		coreWireframe_->Update();
	}
	if (ringWireframe_) {
		Vector3 rot = ringWireframe_->GetWorldTransform().rotation;
		rot.z -= 10.0f * dt;
		ringWireframe_->SetRotation(rot);
		ringWireframe_->Update();
	}

	// 危険色の軌跡（クリムゾン＆オレンジのトレイル）
	Vector3 startPos = prevWorldPos_;
	Vector3 endPos = worldTransform_.translation;
	Vector3 diff = endPos - startPos;
	float totalDist = Length(diff);
	float stepDist = 0.3f;
	int numSteps = static_cast<int>(totalDist / stepDist);
	if (numSteps < 1) {
		numSteps = 1;
	}
	if (numSteps > 12) {
		numSteps = 12;
	}

	for (int i = 0; i < numSteps; ++i) {
		float t = static_cast<float>(i) / static_cast<float>(numSteps);
		Vector3 trailPos = startPos + diff * t;
		Vector4 trailColor = { 1.0f, 0.12f, 0.25f, 1.0f }; // クリムゾンレッド
		Vector3 trailScale = { 0.55f, 0.55f, 0.55f };
		ParticleManager::GetInstance()->Emit("BulletTrail", trailPos, { 0.0f, 0.0f, 0.0f }, trailColor, trailScale, 0.10f, 1);
	}

	// 弾頭の高輝度レッドコア
	Vector4 headColor = { 1.0f, 0.22f, 0.18f, 1.0f };
	ParticleManager::GetInstance()->Emit("BulletTrail", endPos, { 0.0f, 0.0f, 0.0f }, headColor, { 0.75f, 0.75f, 0.75f }, 0.07f, 1);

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
	for (int i = 0; i < 12; ++i) {
		float angle = (static_cast<float>(i) / 12.0f) * 6.2831853f;
		Vector3 vel = {
			std::cos(angle) * 5.0f,
			std::sin(angle) * 5.0f,
			-2.0f
		};
		Vector4 col = ((i % 2) == 0)
			? Vector4{ 1.0f, 0.15f, 0.25f, 1.0f }
			: Vector4{ 1.0f, 0.85f, 0.25f, 1.0f };
		ParticleManager::GetInstance()->Emit("CircleParticle", pos, vel, col, { 0.18f, 0.18f, 0.18f }, 0.30f, 1);
	}
}

Vector3 CounterBullet::GetWorldPosition() {
	return worldTransform_.GetWorldPosition();
}

Vector3 CounterBullet::GetPrevWorldPosition() {
	return prevWorldPos_;
}

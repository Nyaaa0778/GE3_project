#include "FormationDroneEnemy.h"
#include "WireframeObject.h"

#include <MathUtility.h>
#include <TimeManager.h>
#include <GlobalVariables.h>
#include <algorithm>
#include <cmath>

using namespace MyEngine;

using namespace MathUtility;

namespace {
	constexpr float kDroneBodyScale = 0.6f;
	constexpr float kDroneWarningScale = 0.85f;
	constexpr float kSpawnDelayFactor = 0.25f;
	constexpr float kBodyOctahedronRadius = 1.15f;
	constexpr Vector3 kBodyMeshScale = { 1.0f, 0.70f, 1.45f };
	constexpr float kRingRadius = 1.30f;
	constexpr int kRingSegments = 20;
	constexpr Vector4 kDroneBodyColor = { 1.0f, 0.45f, 0.12f, 1.0f };
	constexpr Vector4 kDroneRingColor = { 1.0f, 0.80f, 0.20f, 0.90f };
	constexpr Vector4 kFillBlackColor = { 0.0f, 0.0f, 0.0f, 1.0f };

	constexpr float kBodySpinSpeed = 3.2f;
	constexpr float kRingRotSpeedX = 2.2f;
	constexpr float kRingRotSpeedY = 3.0f;

	constexpr float kSpawnBodyDurationRatio = 0.78f;
	constexpr float kSpawnRingStartRatio = 0.30f;
	constexpr float kSpawnRingDurationRatio = 0.70f;
	constexpr float kSpawnSpinBoostMax = 5.0f;
	constexpr float kSpawnFlickerFreq = 42.0f;
	constexpr float kSpawnFillEnableThreshold = 0.75f;
	constexpr float kSpawnBodySpinRate = 4.5f;
	constexpr float kSpawnRingSpinRateX = 2.6f;
	constexpr float kSpawnRingSpinRateY = 3.4f;
	constexpr float kMinDrawThreshold = 0.001f;

	constexpr float kSineWaveFreqXRatio = 0.5f;
	constexpr float kSineWaveAmpXRatio = 0.4f;
	constexpr float kCircleSpeedRatio = 0.6f;
	constexpr float kSlalomAmpRatio = 1.6f;
	constexpr float kFigureEightFreqYRatio = 2.0f;
	constexpr float kFigureEightAmpYRatio = 0.5f;
	constexpr float kFigureEightSpeedRatio = 0.7f;
	constexpr float kMinVelocityLength = 0.0001f;
	constexpr float kBankRollFactor = 2.0f;
}

FormationDroneEnemy::FormationDroneEnemy() = default;
FormationDroneEnemy::~FormationDroneEnemy() = default;

void FormationDroneEnemy::Initialize(Object3d* model, Camera* camera, const Vector3& basePos, const FormationConfig& config) {
	// 基底クラスの初期化
	EnemyBase::Initialize(model, camera, basePos);

	config_ = config;
	basePos_ = basePos;
	elapsedTime_ = 0.0f;

	// 調整パラメータの登録
	GlobalVariables* gv = GlobalVariables::GetInstance();
	const char* group = "FormationDrone";
	gv->CreateGroup(group);
	gv->AddItem(group, "Score", 150);
	gv->AddItem(group, "DefaultCount", 4);
	gv->AddItem(group, "Speed", 1.0f);
	gv->AddItem(group, "WaveAmplitude", 4.0f);
	gv->AddItem(group, "WaveFrequency", 2.5f);
	gv->AddItem(group, "LifeTime", 12.0f);
	gv->AddItem(group, "CollisionSize", kCollisionSize);

	// コライダーの初期設定 (AABB, 小型)
	SetShape(ColliderShape::kAABB);
	SetAABB({ gv->GetVector3Value(group, "CollisionSize", kCollisionSize) });

	// ドローン用の小型スケール＆警告サイズ・編隊内の時間差出現ディレイ設定
	worldTransform_.scale = { kDroneBodyScale, kDroneBodyScale, kDroneBodyScale };
	baseScale_ = worldTransform_.scale;
	SetWarningScale(kDroneWarningScale);
	SetSpawnDelay(config_.phaseOffset * kSpawnDelayFactor);

	// 幾何学ドローンビジュアル（黒面塗りつぶし＋ネオンアンバーエッジ）
	wireframeColor_ = kDroneBodyColor;
	if (wireframeBody_) {
		wireframeBody_->CreateOctahedron(kBodyOctahedronRadius);
		wireframeBody_->SetColor(wireframeColor_);
		wireframeBody_->SetFillEnabled(true);
		wireframeBody_->SetFillColor(kFillBlackColor);
		wireframeBody_->GetWorldTransform().scale = kBodyMeshScale;
	}

	droneRing_ = std::make_unique<WireframeObject>();
	droneRing_->Initialize();
	droneRing_->CreateRing(kRingRadius, kRingSegments, 0);
	droneRing_->SetCamera(camera_);
	droneRing_->SetColor(kDroneRingColor);
	droneRing_->GetWorldTransform().parent = &worldTransform_;

	// 初期位置の設定
	worldTransform_.translation = CalculatePosition(0.0f);
	worldTransform_.UpdateMatrix();
	if (wireframeBody_) {
		wireframeBody_->Update();
	}
	if (droneRing_) {
		droneRing_->Update();
	}
}

void FormationDroneEnemy::Update() {
	if (!IsAlive()) {
		EnemyBase::Update();
		return;
	}

	float dt = TimeManager::GetInstance()->GetDeltaTime();
	elapsedTime_ += dt;

	// 生存時間を超えたら自動退場（自然消滅）
	if (elapsedTime_ >= config_.lifeTime) {
		state_ = EnemyState::kDead;
		return;
	}

	// 現在位置の保存
	Vector3 prevPos = worldTransform_.translation;

	// 新しい位置の計算と適用
	Vector3 newPos = CalculatePosition(elapsedTime_);
	worldTransform_.translation = newPos;

	// 移動量ベクトルから姿勢（向き・傾き）を計算
	Vector3 velocity = newPos - prevPos;
	UpdateRotation(velocity);

	// 基底クラスの更新（行列更新・ワイヤーフレーム本体更新）
	EnemyBase::Update();

	// ドローン本体のロールスピン＆リング回転
	if (wireframeBody_) {
		wireframeBody_->GetWorldTransform().rotation.z = elapsedTime_ * kBodySpinSpeed;
		wireframeBody_->Update();
	}
	if (droneRing_) {
		auto& tf = droneRing_->GetWorldTransform();
		tf.rotation = { elapsedTime_ * kRingRotSpeedX, elapsedTime_ * kRingRotSpeedY, 0.0f };
		droneRing_->Update();
	}
}

void FormationDroneEnemy::UpdateSpawnVisuals(float materializeProgress, float dt) {
	float bodyProg = (std::clamp)(materializeProgress / kSpawnBodyDurationRatio, 0.0f, 1.0f);
	float ringProg = (std::clamp)((materializeProgress - kSpawnRingStartRatio) / kSpawnRingDurationRatio, 0.0f, 1.0f);

	float spinBoost = 1.0f + (1.0f - materializeProgress) * kSpawnSpinBoostMax;
	float flicker = 0.5f + 0.5f * std::sin(spawnTimer_ * kSpawnFlickerFreq);
	float flash = (1.0f - materializeProgress) * flicker;

	if (wireframeBody_) {
		wireframeBody_->SetDrawRatio(bodyProg);
		wireframeBody_->SetFillEnabled(bodyProg >= kSpawnFillEnableThreshold);
		wireframeBody_->GetWorldTransform().rotation.z += kSpawnBodySpinRate * spinBoost * dt;
		Vector4 col = {
			1.0f,
			kDroneBodyColor.y * (1.0f - flash) + 0.95f * flash,
			kDroneBodyColor.z * (1.0f - flash) + 0.90f * flash,
			0.35f + 0.65f * bodyProg
		};
		wireframeBody_->SetColor(col);
		wireframeBody_->Update();
	}

	if (droneRing_) {
		droneRing_->SetDrawRatio(ringProg);
		auto& tf = droneRing_->GetWorldTransform();
		tf.rotation.x += kSpawnRingSpinRateX * spinBoost * dt;
		tf.rotation.y += kSpawnRingSpinRateY * spinBoost * dt;
		droneRing_->SetColor({ 1.0f, kDroneRingColor.y + 0.20f * flash, kDroneRingColor.z + 0.65f * flash, kDroneRingColor.w * ringProg });
		droneRing_->Update();
	}
}

void FormationDroneEnemy::DrawSpawningBody(float materializeProgress) {
	if (materializeProgress <= kMinDrawThreshold) {
		return;
	}
	if (wireframeBody_ && wireframeBody_->GetDrawRatio() > kMinDrawThreshold) {
		wireframeBody_->Draw();
	}
	if (droneRing_ && droneRing_->GetDrawRatio() > kMinDrawThreshold) {
		droneRing_->Draw();
	}
}

void FormationDroneEnemy::OnSpawnComplete() {
	EnemyBase::OnSpawnComplete();
	if (droneRing_) {
		droneRing_->SetDrawRatio(1.0f);
		droneRing_->SetColor(kDroneRingColor);
		droneRing_->Update();
	}
}

void FormationDroneEnemy::Draw() {
	if (state_ == EnemyState::kDead) {
		return;
	}

	// 出現演出中・死亡演出中は基底クラスに委譲
	if (state_ == EnemyState::kSpawning || state_ == EnemyState::kDying) {
		EnemyBase::Draw();
		return;
	}

	if (wireframeBody_) {
		wireframeBody_->Draw();
	}
	if (droneRing_) {
		droneRing_->Draw();
	}
}

void FormationDroneEnemy::OnCollision() {
	// 撃破
	EnemyBase::OnCollision();
}

Vector3 FormationDroneEnemy::CalculatePosition(float t) {
	Vector3 pos = basePos_ + config_.localOffset;

	switch (config_.pattern) {
	case DroneFlightPattern::kSineWave: {
		// 手前へ前進しつつ、上下・左右にサイン波ウェーブ
		Vector3 forward = config_.moveDirection * (config_.speed * t);
		float waveY = std::sin(t * config_.waveFrequency + config_.phaseOffset) * config_.waveAmplitude;
		float waveX = std::cos(t * config_.waveFrequency * kSineWaveFreqXRatio + config_.phaseOffset) * (config_.waveAmplitude * kSineWaveAmpXRatio);
		pos += forward + Vector3{ waveX, waveY, 0.0f };
		break;
	}
	case DroneFlightPattern::kCircle: {
		// 基準位置の周りを旋回しながら前進
		float angle = t * config_.waveFrequency + config_.phaseOffset;
		Vector3 circleOffset = {
			std::cos(angle) * config_.waveAmplitude,
			std::sin(angle) * config_.waveAmplitude,
			0.0f
		};
		Vector3 forward = config_.moveDirection * (config_.speed * kCircleSpeedRatio * t);
		pos += forward + circleOffset;
		break;
	}
	case DroneFlightPattern::kSlalom: {
		// 左右に大きくS字蛇行しながら前進
		Vector3 forward = config_.moveDirection * (config_.speed * t);
		float waveX = std::sin(t * config_.waveFrequency + config_.phaseOffset) * (config_.waveAmplitude * kSlalomAmpRatio);
		pos += forward + Vector3{ waveX, 0.0f, 0.0f };
		break;
	}
	case DroneFlightPattern::kFigureEight: {
		// 8の字旋回を描きながら前進
		float angle = t * config_.waveFrequency + config_.phaseOffset;
		float waveX = std::sin(angle) * config_.waveAmplitude;
		float waveY = std::sin(angle * kFigureEightFreqYRatio) * (config_.waveAmplitude * kFigureEightAmpYRatio);
		Vector3 forward = config_.moveDirection * (config_.speed * kFigureEightSpeedRatio * t);
		pos += forward + Vector3{ waveX, waveY, 0.0f };
		break;
	}
	}

	return pos;
}

void FormationDroneEnemy::UpdateRotation(const Vector3& velocity) {
	float len = Length(velocity);
	if (len > kMinVelocityLength) {
		// 進行方向に向ける（ヨー・ピッチ）
		float yaw = std::atan2(velocity.x, velocity.z);
		float horizontalLen = std::sqrt(velocity.x * velocity.x + velocity.z * velocity.z);
		float pitch = std::atan2(-velocity.y, horizontalLen);

		// 左右旋回に応じたバンク角（ロール）を付加
		float roll = -velocity.x * kBankRollFactor;

		worldTransform_.rotation = { pitch, yaw, roll };
	}
}

int FormationDroneEnemy::GetScore() const {
	return static_cast<int>(GlobalVariables::GetInstance()->GetIntValue("FormationDrone", "Score", 150));
}

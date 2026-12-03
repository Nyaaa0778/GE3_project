#include "FormationDroneEnemy.h"
#include "WireframeObject.h"

#include <MathUtility.h>
#include <TimeManager.h>
#include <GlobalVariables.h>
#include <algorithm>
#include <cmath>

using namespace MathUtility;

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
	worldTransform_.scale = { 0.6f, 0.6f, 0.6f };
	baseScale_ = worldTransform_.scale;
	SetWarningScale(0.85f);
	SetSpawnDelay(config_.phaseOffset * 0.25f);

	// 幾何学ドローンビジュアル（黒面塗りつぶし＋ネオンアンバーエッジ）
	wireframeColor_ = { 1.0f, 0.45f, 0.12f, 1.0f };
	if (wireframeBody_) {
		wireframeBody_->CreateOctahedron(1.15f);
		wireframeBody_->SetColor(wireframeColor_);
		wireframeBody_->SetFillEnabled(true);
		wireframeBody_->SetFillColor({ 0.0f, 0.0f, 0.0f, 1.0f });
		wireframeBody_->GetWorldTransform().scale = { 1.0f, 0.70f, 1.45f };
	}

	droneRing_ = std::make_unique<WireframeObject>();
	droneRing_->Initialize();
	droneRing_->CreateRing(1.30f, 20, 0);
	droneRing_->SetCamera(camera_);
	droneRing_->SetColor({ 1.0f, 0.80f, 0.20f, 0.90f });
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
		wireframeBody_->GetWorldTransform().rotation.z = elapsedTime_ * 3.2f;
		wireframeBody_->Update();
	}
	if (droneRing_) {
		auto& tf = droneRing_->GetWorldTransform();
		tf.rotation = { elapsedTime_ * 2.2f, elapsedTime_ * 3.0f, 0.0f };
		droneRing_->Update();
	}
}

void FormationDroneEnemy::UpdateSpawnVisuals(float materializeProgress, float dt) {
	float bodyProg = (std::clamp)(materializeProgress / 0.78f, 0.0f, 1.0f);
	float ringProg = (std::clamp)((materializeProgress - 0.30f) / 0.70f, 0.0f, 1.0f);

	float spinBoost = 1.0f + (1.0f - materializeProgress) * 5.0f;
	float flicker = 0.5f + 0.5f * std::sin(spawnTimer_ * 42.0f);
	float flash = (1.0f - materializeProgress) * flicker;

	if (wireframeBody_) {
		wireframeBody_->SetDrawRatio(bodyProg);
		wireframeBody_->SetFillEnabled(bodyProg >= 0.75f);
		wireframeBody_->GetWorldTransform().rotation.z += 4.5f * spinBoost * dt;
		Vector4 col = {
			1.0f,
			0.45f * (1.0f - flash) + 0.95f * flash,
			0.12f * (1.0f - flash) + 0.90f * flash,
			0.35f + 0.65f * bodyProg
		};
		wireframeBody_->SetColor(col);
		wireframeBody_->Update();
	}

	if (droneRing_) {
		droneRing_->SetDrawRatio(ringProg);
		auto& tf = droneRing_->GetWorldTransform();
		tf.rotation.x += 2.6f * spinBoost * dt;
		tf.rotation.y += 3.4f * spinBoost * dt;
		droneRing_->SetColor({ 1.0f, 0.80f + 0.20f * flash, 0.20f + 0.65f * flash, 0.90f * ringProg });
		droneRing_->Update();
	}
}

void FormationDroneEnemy::DrawSpawningBody(float materializeProgress) {
	if (materializeProgress <= 0.001f) {
		return;
	}
	if (wireframeBody_ && wireframeBody_->GetDrawRatio() > 0.001f) {
		wireframeBody_->Draw();
	}
	if (droneRing_ && droneRing_->GetDrawRatio() > 0.001f) {
		droneRing_->Draw();
	}
}

void FormationDroneEnemy::OnSpawnComplete() {
	EnemyBase::OnSpawnComplete();
	if (droneRing_) {
		droneRing_->SetDrawRatio(1.0f);
		droneRing_->SetColor({ 1.0f, 0.80f, 0.20f, 0.90f });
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
		float waveX = std::cos(t * config_.waveFrequency * 0.5f + config_.phaseOffset) * (config_.waveAmplitude * 0.4f);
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
		Vector3 forward = config_.moveDirection * (config_.speed * 0.6f * t);
		pos += forward + circleOffset;
		break;
	}
	case DroneFlightPattern::kSlalom: {
		// 左右に大きくS字蛇行しながら前進
		Vector3 forward = config_.moveDirection * (config_.speed * t);
		float waveX = std::sin(t * config_.waveFrequency + config_.phaseOffset) * (config_.waveAmplitude * 1.6f);
		pos += forward + Vector3{ waveX, 0.0f, 0.0f };
		break;
	}
	case DroneFlightPattern::kFigureEight: {
		// 8の字旋回を描きながら前進
		float angle = t * config_.waveFrequency + config_.phaseOffset;
		float waveX = std::sin(angle) * config_.waveAmplitude;
		float waveY = std::sin(angle * 2.0f) * (config_.waveAmplitude * 0.5f);
		Vector3 forward = config_.moveDirection * (config_.speed * 0.7f * t);
		pos += forward + Vector3{ waveX, waveY, 0.0f };
		break;
	}
	}

	return pos;
}

void FormationDroneEnemy::UpdateRotation(const Vector3& velocity) {
	float len = Length(velocity);
	if (len > 0.0001f) {
		// 進行方向に向ける（ヨー・ピッチ）
		float yaw = std::atan2(velocity.x, velocity.z);
		float horizontalLen = std::sqrt(velocity.x * velocity.x + velocity.z * velocity.z);
		float pitch = std::atan2(-velocity.y, horizontalLen);

		// 左右旋回に応じたバンク角（ロール）を付加
		float roll = -velocity.x * 2.0f;

		worldTransform_.rotation = { pitch, yaw, roll };
	}
}

int FormationDroneEnemy::GetScore() const {
	return static_cast<int>(GlobalVariables::GetInstance()->GetIntValue("FormationDrone", "Score", 150));
}

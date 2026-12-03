#include "RusherEnemy.h"
#include "Player.h"
#include "WireframeObject.h"
#include <MathUtility.h>
#include <MyEngine.h>
#include <algorithm>
#include <cmath>

using namespace MathUtility;

RusherEnemy::RusherEnemy() = default;
RusherEnemy::~RusherEnemy() = default;

void RusherEnemy::Initialize(Object3d* model, Camera* camera, const Vector3& pos, const Player* player) {
	// 基底クラスの初期化
	EnemyBase::Initialize(model, camera, pos);
	player_ = player;
	phase_ = Phase::kIdle;
	rushTimer_ = 0.0f;
	visualTime_ = 0.0f;

	// 調整パラメータの登録
	GlobalVariables* gv = GlobalVariables::GetInstance();
	const char* group = "RusherEnemy";
	gv->CreateGroup(group);
	gv->AddItem(group, "Score", 250);
	gv->AddItem(group, "Speed", kSpeed);
	gv->AddItem(group, "RushSpeed", kRushSpeed);
	gv->AddItem(group, "ApproachRange", kApproachRange);
	gv->AddItem(group, "RushRange", kRushRange);
	gv->AddItem(group, "MaxRushTime", kMaxRushTime);
	gv->AddItem(group, "CollisionSize", kCollisionSize);

	// コライダーの初期設定 (AABB)
	SetShape(ColliderShape::kAABB);
	SetAABB({ gv->GetVector3Value(group, "CollisionSize", kCollisionSize) });

	// 幾何学ワイヤーフレームビジュアル初期化
	InitializeVisuals();
}

void RusherEnemy::InitializeVisuals() {
	// 外殻（基底の wireframeBody_ を正八面体・黒面塗りつぶしに設定）
	wireframeColor_ = { 1.0f, 0.20f, 0.25f, 1.0f };
	if (wireframeBody_) {
		wireframeBody_->CreateOctahedron(0.95f);
		wireframeBody_->SetColor(wireframeColor_);
		wireframeBody_->SetFillEnabled(true);
		wireframeBody_->SetFillColor({ 0.0f, 0.0f, 0.0f, 1.0f });
	}

	// 交差回転するボックスフレーム（黒面塗りつぶし）
	subFrame_ = std::make_unique<WireframeObject>();
	subFrame_->Initialize();
	subFrame_->CreateBox({ 0.90f, 0.90f, 0.90f });
	subFrame_->SetCamera(camera_);
	subFrame_->SetColor({ 1.0f, 0.45f, 0.15f, 1.0f });
	subFrame_->SetFillEnabled(true);
	subFrame_->SetFillColor({ 0.0f, 0.0f, 0.0f, 1.0f });
	subFrame_->GetWorldTransform().parent = &worldTransform_;

	// 外周ジャイロリング
	orbitRing_ = std::make_unique<WireframeObject>();
	orbitRing_->Initialize();
	orbitRing_->CreateRing(1.15f, 24, 0);
	orbitRing_->SetCamera(camera_);
	orbitRing_->SetColor({ 1.0f, 0.30f, 0.20f, 0.85f });
	orbitRing_->GetWorldTransform().parent = &worldTransform_;
}

void RusherEnemy::Update() {
	if (!IsAlive()) {
		EnemyBase::Update();
		return;
	}

	if (player_) {
		switch (phase_) {
		case Phase::kIdle:
			UpdateIdle();
			break;
		case Phase::kApproach:
			UpdateApproach();
			break;
		case Phase::kRush:
			UpdateRush();
			break;
		}
	}

	// 基底クラスのUpdate
	EnemyBase::Update();

	// 幾何学ビジュアル更新
	UpdateVisuals(TimeManager::GetInstance()->GetDeltaTime());
}

void RusherEnemy::UpdateVisuals(float dt) {
	visualTime_ += dt;

	float spinSpeed = 1.0f;
	Vector4 bodyCol = { 1.0f, 0.20f, 0.28f, 1.0f };
	Vector4 subCol  = { 1.0f, 0.48f, 0.15f, 1.0f };
	Vector4 ringCol = { 1.0f, 0.28f, 0.22f, 0.85f };

	if (phase_ == Phase::kApproach) {
		spinSpeed = 2.4f;
		bodyCol = { 1.0f, 0.38f, 0.12f, 1.0f };
		subCol  = { 1.0f, 0.72f, 0.15f, 1.0f };
		ringCol = { 1.0f, 0.55f, 0.15f, 0.95f };
	} else if (phase_ == Phase::kRush) {
		spinSpeed = 6.5f;
		float strobe = (std::sin(visualTime_ * 36.0f) > 0.0f) ? 1.0f : 0.35f;
		bodyCol = { 1.0f, 0.15f + 0.75f * strobe, 0.10f, 1.0f };
		subCol  = { 1.0f, 0.92f, 0.25f, 1.0f };
		ringCol = { 1.0f, 0.20f, 0.15f, 1.0f };
	}

	wireframeColor_ = bodyCol;

	if (wireframeBody_) {
		auto& tf = wireframeBody_->GetWorldTransform();
		tf.rotation.x += 0.7f * spinSpeed * dt;
		tf.rotation.y += 1.1f * spinSpeed * dt;
		wireframeBody_->SetColor(bodyCol);
		wireframeBody_->Update();
	}

	if (subFrame_) {
		auto& tf = subFrame_->GetWorldTransform();
		tf.rotation.x -= 1.2f * spinSpeed * dt;
		tf.rotation.y += 0.9f * spinSpeed * dt;
		tf.rotation.z += 0.8f * spinSpeed * dt;
		subFrame_->SetColor(subCol);
		subFrame_->Update();
	}

	if (orbitRing_) {
		auto& tf = orbitRing_->GetWorldTransform();
		tf.rotation.x = 0.6f + visualTime_ * 1.4f * spinSpeed;
		tf.rotation.y = visualTime_ * 1.9f * spinSpeed;
		orbitRing_->SetColor(ringCol);
		orbitRing_->Update();
	}
}

void RusherEnemy::UpdateSpawnVisuals(float materializeProgress, float dt) {
	visualTime_ += dt;

	float bodyProg = (std::clamp)(materializeProgress / 0.72f, 0.0f, 1.0f);
	float subProg  = (std::clamp)((materializeProgress - 0.18f) / 0.68f, 0.0f, 1.0f);
	float ringProg = (std::clamp)((materializeProgress - 0.38f) / 0.62f, 0.0f, 1.0f);

	float spinBoost = 1.0f + (1.0f - materializeProgress) * 5.5f;
	float flicker = 0.5f + 0.5f * std::sin(visualTime_ * 40.0f);
	float flash = (1.0f - materializeProgress) * flicker;

	if (wireframeBody_) {
		wireframeBody_->SetDrawRatio(bodyProg);
		wireframeBody_->SetFillEnabled(bodyProg >= 0.75f);
		auto& tf = wireframeBody_->GetWorldTransform();
		tf.rotation.x += 0.9f * spinBoost * dt;
		tf.rotation.y += 1.4f * spinBoost * dt;
		Vector4 col = {
			1.0f,
			0.20f * (1.0f - flash) + 0.90f * flash,
			0.25f * (1.0f - flash) + 0.95f * flash,
			0.35f + 0.65f * bodyProg
		};
		wireframeBody_->SetColor(col);
		wireframeBody_->Update();
	}

	if (subFrame_) {
		subFrame_->SetDrawRatio(subProg);
		subFrame_->SetFillEnabled(subProg >= 0.75f);
		auto& tf = subFrame_->GetWorldTransform();
		tf.rotation.x -= 1.3f * spinBoost * dt;
		tf.rotation.y += 1.0f * spinBoost * dt;
		tf.rotation.z += 0.9f * spinBoost * dt;
		Vector4 col = {
			1.0f,
			0.45f * (1.0f - flash) + 0.95f * flash,
			0.15f * (1.0f - flash) + 0.85f * flash,
			0.30f + 0.70f * subProg
		};
		subFrame_->SetColor(col);
		subFrame_->Update();
	}

	if (orbitRing_) {
		orbitRing_->SetDrawRatio(ringProg);
		auto& tf = orbitRing_->GetWorldTransform();
		tf.rotation.x = 0.6f + visualTime_ * 1.6f * spinBoost;
		tf.rotation.y = visualTime_ * 2.1f * spinBoost;
		orbitRing_->SetColor({ 1.0f, 0.35f + 0.55f * flash, 0.20f + 0.60f * flash, 0.85f * ringProg });
		orbitRing_->Update();
	}
}

void RusherEnemy::DrawSpawningBody(float materializeProgress) {
	if (materializeProgress <= 0.001f) {
		return;
	}
	if (wireframeBody_ && wireframeBody_->GetDrawRatio() > 0.001f) {
		wireframeBody_->Draw();
	}
	if (subFrame_ && subFrame_->GetDrawRatio() > 0.001f) {
		subFrame_->Draw();
	}
	if (orbitRing_ && orbitRing_->GetDrawRatio() > 0.001f) {
		orbitRing_->Draw();
	}
}

void RusherEnemy::OnSpawnComplete() {
	EnemyBase::OnSpawnComplete();
	if (subFrame_) {
		subFrame_->SetDrawRatio(1.0f);
		subFrame_->SetFillEnabled(true);
		subFrame_->SetColor({ 1.0f, 0.45f, 0.15f, 1.0f });
		subFrame_->Update();
	}
	if (orbitRing_) {
		orbitRing_->SetDrawRatio(1.0f);
		orbitRing_->SetColor({ 1.0f, 0.30f, 0.20f, 0.85f });
		orbitRing_->Update();
	}
}

void RusherEnemy::Draw() {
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
	if (subFrame_) {
		subFrame_->Draw();
	}
	if (orbitRing_) {
		orbitRing_->Draw();
	}
}

void RusherEnemy::UpdateIdle() {
	Vector3 playerPos = player_->GetWorldTransform()->GetWorldPosition();
	Vector3 myPos = worldTransform_.GetWorldPosition();

	// 3次元空間でプレイヤーとの距離を計算
	Vector3 toPlayer = playerPos - myPos;
	float length = Length(toPlayer);

	// 一定の索敵範囲に入ったら接近状態（Approach）へ
	float approachRange = GlobalVariables::GetInstance()->GetFloatValue("RusherEnemy", "ApproachRange", kApproachRange);
	if (length <= approachRange) {
		phase_ = Phase::kApproach;
	}
}

void RusherEnemy::UpdateApproach() {
	Vector3 playerPos = player_->GetWorldTransform()->GetWorldPosition();
	Vector3 myPos = worldTransform_.GetWorldPosition();

	// プレイヤーに向かう方向ベクトル
	Vector3 toPlayer = playerPos - myPos;
	float length = Length(toPlayer);

	GlobalVariables* gv = GlobalVariables::GetInstance();
	float moveSpeed = gv->GetFloatValue("RusherEnemy", "Speed", kSpeed);
	float rushRange = gv->GetFloatValue("RusherEnemy", "RushRange", kRushRange);
	float maxRushTime = gv->GetFloatValue("RusherEnemy", "MaxRushTime", kMaxRushTime);

	if (length > 0.0f) {
		// 正規化した速度でゆっくり接近
		Vector3 move = Normalize(toPlayer) * moveSpeed;
		worldTransform_.translation += move;
	}

	// 突撃範囲に入ったら突進状態（Rush）へ
	if (length <= rushRange) {
		phase_ = Phase::kRush;
		// 突進する方向をロック
		if (length > 0.0f) {
			rushDirection_ = Normalize(toPlayer);
		} else {
			rushDirection_ = { 0.0f, 0.0f, -1.0f }; // デフォルトは手前（Z-）方向
		}
		rushTimer_ = maxRushTime;
	}
}

void RusherEnemy::UpdateRush() {
	// 突進方向に高速移動
	float rushSpeed = GlobalVariables::GetInstance()->GetFloatValue("RusherEnemy", "RushSpeed", kRushSpeed);
	worldTransform_.translation += rushDirection_ * rushSpeed;

	// タイマー更新
	rushTimer_ -= TimeManager::GetInstance()->GetDeltaTime();

	// 突進が終了したら待機状態へ
	if (rushTimer_ <= 0.0f) {
		phase_ = Phase::kIdle;
	}
}

int RusherEnemy::GetScore() const {
	return static_cast<int>(GlobalVariables::GetInstance()->GetIntValue("RusherEnemy", "Score", 250));
}

void RusherEnemy::OnCollision() {
	// 基底クラスの衝突処理を呼び出し、生存フラグを落とす
	EnemyBase::OnCollision();

	// 衝突時の独自処理（例：ぶつかったら待機状態に戻す）
	phase_ = Phase::kIdle;
}

#include "CounterEnemy.h"

#include <MyEngine.h>
#include <MathUtility.h>
#include <algorithm>
#include <cmath>
#include <numbers>
#include <vector>

#include "Object3d.h"
#include "Player.h"
#include "WireframeObject.h"
#include "ParticleManager.h"
#include "TimeManager.h"
#include "Random.h"

using namespace MyEngine;

using namespace MathUtility;

namespace {
	constexpr float kTwoPi = 2.0f * std::numbers::pi_v<float>;
	constexpr float kEngageMinDistZ = -5.0f;
	constexpr float kHoverAnchorMaxX = 8.0f;
	constexpr float kHoverAnchorMaxY = 4.0f;
	constexpr float kHoverAnchorWeight = 0.5f;
	constexpr float kHoverSwayFreqX = 1.4f;
	constexpr float kHoverSwayAmpX = 3.5f;
	constexpr float kHoverSwayFreqY = 1.9f;
	constexpr float kHoverSwayAmpY = 1.3f;
	constexpr float kHoverFollowRate = 4.5f;
	constexpr float kCounterAlignRate = 8.0f;
	constexpr float kAttackOpenSpinRate = 2.2f;
	constexpr float kRetreatClimbSpeed = 2.5f;
	constexpr float kRetreatDespawnOffsetZ = 15.0f;
}

CounterEnemy::CounterEnemy() = default;
CounterEnemy::~CounterEnemy() = default;

void CounterEnemy::Initialize(Object3d* model, Camera* camera, const Vector3& pos, const Player* player) {
	EnemyBase::Initialize(model, camera, pos);
	player_ = player;

	// 最初からカウンター待ち状態で出現！
	stance_ = Stance::kCounterStance;
	stanceTimer_ = 0.0f;
	totalTime_ = 0.0f;
	hasFiredInCurrentOpen_ = false;

	isEngaged_ = false;
	isRetreating_ = false;
	engageTimer_ = 0.0f;
	hoverAnchorOffset_ = { 0.0f, 0.0f, 0.0f };

	reflectFlashTimer_ = 0.0f;
	shotRequests_.clear();

	// 調整パラメータの登録
	GlobalVariables* gv = GlobalVariables::GetInstance();
	const char* group = "CounterEnemy";
	gv->CreateGroup(group);
	gv->AddItem(group, "Score", 400);
	gv->AddItem(group, "CounterWaitDuration", kCounterWaitDuration);
	gv->AddItem(group, "AttackChargeTime", kAttackChargeTime);
	gv->AddItem(group, "AttackOpenDuration", kAttackOpenDuration);
	gv->AddItem(group, "ReflectedBulletSpeed", kReflectedBulletSpeed);
	gv->AddItem(group, "AttackBulletSpeed", kAttackBulletSpeed);
	gv->AddItem(group, "EngageDistance", kEngageDistance);
	gv->AddItem(group, "HoverOffsetZ", kHoverOffsetZ);
	gv->AddItem(group, "MaxEngageTime", kMaxEngageTime);
	gv->AddItem(group, "ReflectFlashDuration", kReflectFlashDuration);
	gv->AddItem(group, "CollisionSize", kCollisionSize);

	// コライダー設定
	SetShape(ColliderShape::kAABB);
	SetAABB({ gv->GetVector3Value(group, "CollisionSize", kCollisionSize) });

	// 強敵なので警告マーカーを少し大きめに設定
	SetWarningScale(1.25f);

	// 本体＆盾のビジュアル初期化（初期スケール1.0で即座に盾展開）
	InitializeVisuals();
}

void CounterEnemy::InitializeVisuals() {
	// 1. 本体外殻（正八面体ワイヤーフレーム・黒面塗りつぶし）
	bodyShell_ = std::make_unique<WireframeObject>();
	bodyShell_->Initialize();
	bodyShell_->CreateOctahedron(1.05f);
	bodyShell_->SetCamera(camera_);
	bodyShell_->SetColor({ 1.0f, 0.12f, 0.25f, 1.0f });
	bodyShell_->SetFillEnabled(true);
	bodyShell_->SetFillColor({ 0.0f, 0.0f, 0.0f, 1.0f });

	// 2. 本体中心核（ボックスワイヤーフレーム・黒面塗りつぶし）
	bodyCore_ = std::make_unique<WireframeObject>();
	bodyCore_->Initialize();
	bodyCore_->CreateBox({ 0.9f, 0.9f, 0.9f });
	bodyCore_->SetCamera(camera_);
	bodyCore_->SetColor({ 1.0f, 0.35f, 0.55f, 1.0f });
	bodyCore_->SetFillEnabled(true);
	bodyCore_->SetFillColor({ 0.0f, 0.0f, 0.0f, 1.0f });

	// 3. 3重六角形ハニカムエネルギーシールド（半透明赤発光面＋高輝度ネオンエッジ）
	shieldHex_ = std::make_unique<WireframeObject>();
	shieldHex_->Initialize();

	const int kSides = 6;
	const float outerR = 1.55f;
	const float midR   = 1.05f;
	const float innerR = 0.55f;
	const float twoPi  = 2.0f * std::numbers::pi_v<float>;

	std::vector<Vector4> hexVerts;
	std::vector<uint32_t> hexLineIndices;
	std::vector<uint32_t> hexFillIndices;
	hexVerts.reserve(1 + kSides * 3);

	// 頂点0: 中心
	hexVerts.push_back({ 0.0f, 0.0f, 0.0f, 1.0f });
	// 頂点1..6: 外周六角形
	for (int i = 0; i < kSides; ++i) {
		float angle = (static_cast<float>(i) / static_cast<float>(kSides)) * twoPi + std::numbers::pi_v<float> / 6.0f;
		hexVerts.push_back({ std::cos(angle) * outerR, std::sin(angle) * outerR, 0.0f, 1.0f });
	}
	// 頂点7..12: 中間六角形
	for (int i = 0; i < kSides; ++i) {
		float angle = (static_cast<float>(i) / static_cast<float>(kSides)) * twoPi + std::numbers::pi_v<float> / 6.0f;
		hexVerts.push_back({ std::cos(angle) * midR, std::sin(angle) * midR, 0.0f, 1.0f });
	}
	// 頂点13..18: 内周六角形
	for (int i = 0; i < kSides; ++i) {
		float angle = (static_cast<float>(i) / static_cast<float>(kSides)) * twoPi + std::numbers::pi_v<float> / 6.0f;
		hexVerts.push_back({ std::cos(angle) * innerR, std::sin(angle) * innerR, 0.0f, 1.0f });
	}

	const uint32_t outerBase = 1;
	const uint32_t midBase   = 1 + kSides;
	const uint32_t innerBase = 1 + kSides * 2;

	for (uint32_t i = 0; i < static_cast<uint32_t>(kSides); ++i) {
		uint32_t next = (i + 1) % static_cast<uint32_t>(kSides);
		// 3重の六角形リングライン
		hexLineIndices.push_back(outerBase + i); hexLineIndices.push_back(outerBase + next);
		hexLineIndices.push_back(midBase + i);   hexLineIndices.push_back(midBase + next);
		hexLineIndices.push_back(innerBase + i); hexLineIndices.push_back(innerBase + next);
		// 6本の放射リブ（外周〜中心）
		hexLineIndices.push_back(outerBase + i); hexLineIndices.push_back(0);
		// ハニカム斜めトラス（外周と中間を斜めに結ぶ）
		hexLineIndices.push_back(outerBase + i); hexLineIndices.push_back(midBase + next);

		// 面（六角形ファン）
		hexFillIndices.push_back(0);
		hexFillIndices.push_back(outerBase + i);
		hexFillIndices.push_back(outerBase + next);
	}

	shieldHex_->CreateCustomMesh(hexVerts, hexLineIndices, hexFillIndices);
	shieldHex_->SetCamera(camera_);
	shieldHex_->SetBlendMode(BlendMode::kAdd);
	shieldHex_->SetColor({ 1.0f, 0.15f, 0.25f, 1.0f });
	shieldHex_->SetFillEnabled(true);
	shieldHex_->SetFillScale(1.0f);
	shieldHex_->SetFillColor({ 1.0f, 0.06f, 0.15f, 0.32f });

	// 4. 逆回転する六芒星（ダビデの星）エネルギーフレーム
	shieldStar_ = std::make_unique<WireframeObject>();
	shieldStar_->Initialize();
	{
		const float starR = 1.45f;
		std::vector<Vector4> starVerts;
		std::vector<uint32_t> starIndices;
		for (int i = 0; i < 6; ++i) {
			float angle = (static_cast<float>(i) / 6.0f) * twoPi;
			starVerts.push_back({ std::cos(angle) * starR, std::sin(angle) * starR, 0.0f, 1.0f });
		}
		// 正三角形1 (0-2-4) と 逆正三角形2 (1-3-5)
		starIndices = {
			0, 2,  2, 4,  4, 0,
			1, 3,  3, 5,  5, 1
		};
		shieldStar_->CreateCustomMesh(starVerts, starIndices);
	}
	shieldStar_->SetCamera(camera_);
	shieldStar_->SetBlendMode(BlendMode::kAdd);
	shieldStar_->SetColor({ 1.0f, 0.35f, 0.15f, 0.95f });

	// 5. 外周警告リング（シンプルな円リング）
	shieldOuterRing_ = std::make_unique<WireframeObject>();
	shieldOuterRing_->Initialize();
	shieldOuterRing_->CreateRing(1.75f, 32, 0);
	shieldOuterRing_->SetCamera(camera_);
	shieldOuterRing_->SetBlendMode(BlendMode::kAdd);
	shieldOuterRing_->SetColor({ 1.0f, 0.20f, 0.55f, 1.0f });

	// 6. 外側へ広がり続けるエネルギー波紋リング（パルスリング）
	shieldPulseRing_ = std::make_unique<WireframeObject>();
	shieldPulseRing_->Initialize();
	shieldPulseRing_->CreateRing(1.0f, 24, 0);
	shieldPulseRing_->SetCamera(camera_);
	shieldPulseRing_->SetBlendMode(BlendMode::kAdd);
	shieldPulseRing_->SetColor({ 1.0f, 0.15f, 0.25f, 0.9f });

	// 7. 中央のカウンター警告「×」マーク（ガード中＝撃つと危険！を直感的に表示）
	shieldCross_ = std::make_unique<WireframeObject>();
	shieldCross_->Initialize();
	{
		const float d = 0.55f;
		const float t = 0.07f; // 二重線で太く見せるオフセット
		std::vector<Vector4> crossVerts = {
			{-d, -d + t, 0.0f, 1.0f}, { d - t,  d, 0.0f, 1.0f},
			{-d + t, -d, 0.0f, 1.0f}, { d,  d - t, 0.0f, 1.0f},
			{-d,  d - t, 0.0f, 1.0f}, { d - t, -d, 0.0f, 1.0f},
			{-d + t,  d, 0.0f, 1.0f}, { d, -d + t, 0.0f, 1.0f},
		};
		std::vector<uint32_t> crossIndices = {
			0, 1,  2, 3,
			4, 5,  6, 7
		};
		shieldCross_->CreateCustomMesh(crossVerts, crossIndices);
	}
	shieldCross_->SetCamera(camera_);
	shieldCross_->SetBlendMode(BlendMode::kAdd);
	shieldCross_->SetColor({ 1.0f, 0.85f, 0.85f, 1.0f });

	// 出現直後から盾をフル展開
	shieldScale_ = 1.0f;
	shieldRotZ_ = 0.0f;
	ringRotZ_ = 0.0f;
	pulsePhase_ = 0.0f;
}

void CounterEnemy::Update() {
	if (!IsAlive()) {
		EnemyBase::Update();
		return;
	}

	float dt = TimeManager::GetInstance()->GetDeltaTime();
	totalTime_ += dt;

	if (reflectFlashTimer_ > 0.0f) {
		reflectFlashTimer_ = (std::max)(0.0f, reflectFlashTimer_ - dt);
	}

	// 1. 移動・並走ホバリング更新
	UpdateMovement(dt);

	// 2. 構え・攻撃サイクル更新
	UpdateStance(dt);

	// 3. 基底クラス更新（ワールド行列更新）
	EnemyBase::Update();

	// 4. 本体＆シールドビジュアル更新
	UpdateVisuals(dt);
}

void CounterEnemy::UpdateMovement(float dt) {
	if (!player_) {
		return;
	}

	Vector3 playerPos = player_->GetWorldTransform()->GetWorldPosition();
	Vector3 myPos = worldTransform_.translation;
	float distZ = myPos.z - playerPos.z;

	if (!isEngaged_ && !isRetreating_) {
		// プレイヤーが一定距離まで近づいたら交戦ホバリング開始
		float engageDistance = GlobalVariables::GetInstance()->GetFloatValue("CounterEnemy", "EngageDistance", kEngageDistance);
		if (distZ <= engageDistance && distZ >= kEngageMinDistZ) {
			isEngaged_ = true;
			engageTimer_ = 0.0f;
			hoverAnchorOffset_.x = std::clamp(myPos.x - playerPos.x, -kHoverAnchorMaxX, kHoverAnchorMaxX);
			hoverAnchorOffset_.y = std::clamp(myPos.y - playerPos.y, -kHoverAnchorMaxY, kHoverAnchorMaxY);
		}
	} else if (isEngaged_) {
		engageTimer_ += dt;

		// プレイヤー前方 kHoverOffsetZ に並走しつつ、左右にゆったり揺れる
		float swayX = std::sin(engageTimer_ * kHoverSwayFreqX) * kHoverSwayAmpX;
		float swayY = std::cos(engageTimer_ * kHoverSwayFreqY) * kHoverSwayAmpY;

		Vector3 targetPos = {
			playerPos.x + hoverAnchorOffset_.x * kHoverAnchorWeight + swayX,
			playerPos.y + hoverAnchorOffset_.y * kHoverAnchorWeight + swayY,
			playerPos.z + GlobalVariables::GetInstance()->GetFloatValue("CounterEnemy", "HoverOffsetZ", kHoverOffsetZ)
		};

		float followRate = (std::min)(1.0f, dt * kHoverFollowRate);
		worldTransform_.translation = worldTransform_.translation + (targetPos - worldTransform_.translation) * followRate;

		if (stance_ == Stance::kCounterStance) {
			float alignFactor = 1.0f - (std::min)(1.0f, dt * kCounterAlignRate);
			worldTransform_.rotation.y *= alignFactor;
			worldTransform_.rotation.x *= alignFactor;
		} else {
			worldTransform_.rotation.y += kAttackOpenSpinRate * dt;
		}

		// 一定時間経過したら離脱フェーズへ
		float maxEngageTime = GlobalVariables::GetInstance()->GetFloatValue("CounterEnemy", "MaxEngageTime", kMaxEngageTime);
		if (engageTimer_ >= maxEngageTime) {
			isEngaged_ = false;
			isRetreating_ = true;
		}
	} else if (isRetreating_) {
		worldTransform_.translation.y += kRetreatClimbSpeed * dt;
		if (myPos.z < playerPos.z - kRetreatDespawnOffsetZ) {
			state_ = EnemyState::kDead;
		}
	}
}

void CounterEnemy::UpdateStance(float dt) {
	// 交戦開始前（遠距離にいる間）もずっとカウンター待ち状態を維持！
	// （遠くから撃たれても必ずカウンターする）
	if (!isEngaged_ && !isRetreating_) {
		stance_ = Stance::kCounterStance;
		stanceTimer_ = 0.0f;
		return;
	}

	stanceTimer_ += dt;

	switch (stance_) {
	case Stance::kCounterStance:
		// カウンター構え中：バリアの縁から赤いエネルギー火花が派手にゆらめく
		if (Random::RangeInt(0, 1) == 0) {
			Vector3 shieldPos = worldTransform_.GetWorldPosition() + Vector3{ 0.0f, 0.0f, -1.45f };
			float angle = Random::RangeFloat(0.0f, kTwoPi);
			Vector3 pPos = shieldPos + Vector3{ std::cos(angle) * 1.55f, std::sin(angle) * 1.55f, 0.0f };
			Vector3 vel = { std::cos(angle) * 2.0f, std::sin(angle) * 2.0f, -2.0f };
			Vector4 pCol = (Random::RangeInt(0, 2) == 0)
				? Vector4{ 1.0f, 0.65f, 0.20f, 0.95f }  // オレンジ火花
				: Vector4{ 1.0f, 0.12f, 0.28f, 0.95f }; // クリムゾンレッド
			ParticleManager::GetInstance()->Emit(
				"CircleParticle", pPos, vel,
				pCol, { 0.18f, 0.18f, 0.18f }, 0.26f, 1);
		}

		// 一定時間カウンター待ちしたら、プレイヤーへ攻撃するため盾を解除する！
		if (stanceTimer_ >= GlobalVariables::GetInstance()->GetFloatValue("CounterEnemy", "CounterWaitDuration", kCounterWaitDuration)) {
			stance_ = Stance::kAttackOpen;
			stanceTimer_ = 0.0f;
			hasFiredInCurrentOpen_ = false;

			// 盾解除の瞬間：シアン粒子が外へ弾け「今だ！撃てる！」を明示
			Vector3 myPos = worldTransform_.GetWorldPosition();
			for (int i = 0; i < 10; ++i) {
				float angle = (static_cast<float>(i) / 10.0f) * kTwoPi;
				Vector3 vel = { std::cos(angle) * 4.0f, std::sin(angle) * 4.0f, -1.0f };
				ParticleManager::GetInstance()->Emit(
					"CircleParticle", myPos, vel,
					{ 0.15f, 0.95f, 1.0f, 1.0f }, { 0.18f, 0.18f, 0.18f }, 0.28f, 1);
			}
		}
		break;

	case Stance::kAttackOpen:
		// 攻撃チャージ中：ゴールド粒子を中心に集める（この間もカウンター解除中で撃破可能！）
		if (!hasFiredInCurrentOpen_) {
			if (Random::RangeInt(0, 1) == 0) {
				Vector3 myPos = worldTransform_.GetWorldPosition();
				float angle = Random::RangeFloat(0.0f, kTwoPi);
				float r = 1.8f;
				Vector3 offset = { std::cos(angle) * r, std::sin(angle) * r, -0.8f };
				Vector3 vel = { -offset.x * 3.0f, -offset.y * 3.0f, 0.0f };
				ParticleManager::GetInstance()->Emit(
					"CircleParticle", myPos + offset, vel,
					{ 1.0f, 0.90f, 0.20f, 0.95f }, { 0.15f, 0.15f, 0.15f }, 0.22f, 1);
			}

			// チャージ完了：プレイヤーへ向けて攻撃弾を発射！
			GlobalVariables* gv = GlobalVariables::GetInstance();
			float attackChargeTime = gv->GetFloatValue("CounterEnemy", "AttackChargeTime", kAttackChargeTime);
			if (stanceTimer_ >= attackChargeTime) {
				hasFiredInCurrentOpen_ = true;
				Vector3 muzzlePos = worldTransform_.GetWorldPosition() + Vector3{ 0.0f, 0.0f, -1.4f };
				float attackBulletSpeed = gv->GetFloatValue("CounterEnemy", "AttackBulletSpeed", kAttackBulletSpeed);
				shotRequests_.push_back({ muzzlePos, attackBulletSpeed });

				// 発射マズルフラッシュ粒子
				for (int i = 0; i < 8; ++i) {
					float angle = (static_cast<float>(i) / 8.0f) * kTwoPi;
					Vector3 vel = { std::cos(angle) * 3.5f, std::sin(angle) * 3.5f, -3.0f };
					ParticleManager::GetInstance()->Emit(
						"CircleParticle", muzzlePos, vel,
						{ 1.0f, 0.85f, 0.20f, 1.0f }, { 0.20f, 0.20f, 0.20f }, 0.22f, 1);
				}
			}
		}

		// 攻撃後の隙が終わったら再び盾を展開してカウンター待ちへ戻る！
		if (stanceTimer_ >= GlobalVariables::GetInstance()->GetFloatValue("CounterEnemy", "AttackOpenDuration", kAttackOpenDuration)) {
			stance_ = Stance::kCounterStance;
			stanceTimer_ = 0.0f;

			// 盾再展開の瞬間：赤いリング状スパークで「またカウンター状態に入った！」を通知
			Vector3 shieldPos = worldTransform_.GetWorldPosition() + Vector3{ 0.0f, 0.0f, -1.5f };
			for (int i = 0; i < 12; ++i) {
				float angle = (static_cast<float>(i) / 12.0f) * kTwoPi;
				Vector3 vel = { std::cos(angle) * 4.5f, std::sin(angle) * 4.5f, -1.0f };
				ParticleManager::GetInstance()->Emit(
					"CircleParticle", shieldPos, vel,
					{ 1.0f, 0.15f, 0.35f, 1.0f }, { 0.18f, 0.18f, 0.18f }, 0.25f, 1);
			}
		}
		break;
	}
}

void CounterEnemy::UpdateVisuals(float dt) {
	Vector3 myPos = worldTransform_.GetWorldPosition();
	Vector4 bodyColor = GetCurrentBodyColor();

	// 本体外殻＆コアの更新
	if (bodyShell_) {
		float flashDur = (std::max)(0.01f, GlobalVariables::GetInstance()->GetFloatValue("CounterEnemy", "ReflectFlashDuration", kReflectFlashDuration));
		float shellScale = (reflectFlashTimer_ > 0.0f) ? (1.0f + 0.25f * (reflectFlashTimer_ / flashDur)) : 1.0f;
		bodyShell_->SetPosition(myPos);
		bodyShell_->SetRotation({ totalTime_ * 0.7f, totalTime_ * 1.1f, 0.0f });
		bodyShell_->SetScale({ shellScale, shellScale, shellScale });
		bodyShell_->SetColor(bodyColor);
		bodyShell_->Update();
	}

	if (bodyCore_) {
		Vector4 coreColor = (stance_ == Stance::kCounterStance)
			? Vector4{ 1.0f, 0.35f, 0.65f, 1.0f }
			: Vector4{ 1.0f, 0.92f, 0.25f, 1.0f };
		if (reflectFlashTimer_ > 0.0f) {
			coreColor = { 1.0f, 1.0f, 1.0f, 1.0f };
		}
		bodyCore_->SetPosition(myPos);
		bodyCore_->SetRotation({ -totalTime_ * 1.6f, totalTime_ * 1.9f, totalTime_ * 0.8f });
		bodyCore_->SetScale({ 0.85f, 0.85f, 0.85f });
		bodyCore_->SetColor(coreColor);
		bodyCore_->Update();
	}

	// エネルギーシールド（盾）の更新
	float targetScale = (stance_ == Stance::kCounterStance) ? 1.0f : 0.0f;
	float pulse = 0.5f + 0.5f * std::sin(totalTime_ * 14.0f);
	float slowPulse = 0.5f + 0.5f * std::sin(totalTime_ * 6.0f);
	Vector4 hexColor = { 1.0f, 0.15f + 0.20f * pulse, 0.22f + 0.30f * pulse, 1.0f };
	Vector4 hexFillColor = { 1.0f, 0.05f + 0.06f * pulse, 0.12f + 0.08f * pulse, 0.28f + 0.16f * slowPulse };
	Vector4 starColor = { 1.0f, 0.45f + 0.30f * pulse, 0.15f, 1.0f };
	Vector4 ringColor = { 1.0f, 0.18f, 0.48f, 1.0f };
	Vector4 crossColor = (std::sin(totalTime_ * 18.0f) > 0.0f)
		? Vector4{ 1.0f, 0.92f, 0.92f, 1.0f }
		: Vector4{ 1.0f, 0.18f, 0.22f, 0.95f };

	if (stance_ == Stance::kCounterStance) {
		shieldRotZ_ += 1.6f * dt;
		ringRotZ_ -= 3.6f * dt;
		pulsePhase_ += dt * 1.65f; // 約0.6秒ごとに外側へ波紋が広がる
		if (pulsePhase_ >= 1.0f) {
			pulsePhase_ -= 1.0f;
		}
	} else {
		shieldRotZ_ += 4.5f * dt;
		ringRotZ_ -= 4.5f * dt;
		hexColor = { 0.2f, 0.9f, 1.0f, 0.5f };
		hexFillColor = { 0.1f, 0.7f, 1.0f, 0.12f };
		starColor = { 0.2f, 0.9f, 1.0f, 0.5f };
		ringColor = { 0.2f, 0.9f, 1.0f, 0.5f };
		crossColor = { 0.2f, 0.9f, 1.0f, 0.0f };
	}

	// カウンター発動瞬間：純白＆ゴールドの大フラッシュ＆強力バウンス拡大！
	float bounceBoost = 0.0f;
	if (reflectFlashTimer_ > 0.0f) {
		float flashDur = (std::max)(0.01f, GlobalVariables::GetInstance()->GetFloatValue("CounterEnemy", "ReflectFlashDuration", kReflectFlashDuration));
		float flashT = reflectFlashTimer_ / flashDur;
		bounceBoost = 0.55f * flashT;
		hexColor = { 1.0f, 1.0f, 1.0f, 1.0f };
		hexFillColor = { 1.0f, 0.95f, 0.75f, 0.65f * flashT + 0.25f };
		starColor = { 1.0f, 0.95f, 0.40f, 1.0f };
		ringColor = { 1.0f, 1.0f, 1.0f, 1.0f };
		crossColor = { 1.0f, 1.0f, 1.0f, 1.0f };
	}

	shieldScale_ += (targetScale - shieldScale_) * (std::min)(1.0f, dt * 18.0f);
	float breathe = (stance_ == Stance::kCounterStance) ? (1.0f + 0.04f * std::sin(totalTime_ * 8.0f)) : 1.0f;
	float finalScale = (std::max)(0.0f, shieldScale_ * breathe + bounceBoost);

	Vector3 shieldWorldPos = myPos + Vector3{ 0.0f, 0.0f, -1.45f };

	if (shieldHex_) {
		shieldHex_->SetPosition(shieldWorldPos);
		shieldHex_->SetRotation({ 0.0f, 0.0f, shieldRotZ_ });
		shieldHex_->SetScale({ finalScale, finalScale, finalScale });
		shieldHex_->SetColor(hexColor);
		shieldHex_->SetFillColor(hexFillColor);
		shieldHex_->Update();
	}

	if (shieldStar_) {
		shieldStar_->SetPosition(shieldWorldPos + Vector3{ 0.0f, 0.0f, -0.04f });
		shieldStar_->SetRotation({ 0.0f, 0.0f, -shieldRotZ_ * 1.4f });
		shieldStar_->SetScale({ finalScale, finalScale, finalScale });
		shieldStar_->SetColor(starColor);
		shieldStar_->Update();
	}

	if (shieldOuterRing_) {
		shieldOuterRing_->SetPosition(shieldWorldPos + Vector3{ 0.0f, 0.0f, -0.06f });
		shieldOuterRing_->SetRotation({ 0.0f, 0.0f, ringRotZ_ });
		shieldOuterRing_->SetScale({ finalScale, finalScale, finalScale });
		shieldOuterRing_->SetColor(ringColor);
		shieldOuterRing_->Update();
	}

	if (shieldPulseRing_) {
		float waveScale = finalScale * (0.55f + pulsePhase_ * 1.45f);
		float waveAlpha = (1.0f - pulsePhase_) * (1.0f - pulsePhase_) * 0.95f * shieldScale_;
		shieldPulseRing_->SetPosition(shieldWorldPos + Vector3{ 0.0f, 0.0f, -0.10f });
		shieldPulseRing_->SetRotation({ 0.0f, 0.0f, shieldRotZ_ * 0.5f });
		shieldPulseRing_->SetScale({ waveScale, waveScale, waveScale });
		shieldPulseRing_->SetColor({ 1.0f, 0.22f, 0.30f, waveAlpha });
		shieldPulseRing_->Update();
	}

	if (shieldCross_) {
		float crossScale = finalScale * (0.95f + 0.10f * pulse);
		shieldCross_->SetPosition(shieldWorldPos + Vector3{ 0.0f, 0.0f, -0.12f });
		shieldCross_->SetRotation({ 0.0f, 0.0f, 0.0f });
		shieldCross_->SetScale({ crossScale, crossScale, crossScale });
		shieldCross_->SetColor(crossColor);
		shieldCross_->Update();
	}
}

Vector4 CounterEnemy::GetCurrentBodyColor() const {
	// 反射直後は純白フラッシュ
	if (reflectFlashTimer_ > 0.0f) {
		return { 1.0f, 1.0f, 1.0f, 1.0f };
	}

	if (stance_ == Stance::kCounterStance) {
		// カウンター構え中：危険なクリムゾンレッド
		float pulse = 0.5f + 0.5f * std::sin(totalTime_ * 14.0f);
		return { 1.0f, 0.08f + 0.10f * pulse, 0.20f + 0.25f * pulse, 1.0f };
	} else {
		// 攻撃・カウンター解除中：鮮やかなシアン（撃破チャンス！）
		return { 0.15f, 0.95f, 1.0f, 1.0f };
	}
}

void CounterEnemy::UpdateSpawnVisuals(float materializeProgress, float dt) {
	totalTime_ += dt;
	Vector3 myPos = worldTransform_.GetWorldPosition();

	float coreProg   = (std::clamp)(materializeProgress / 0.60f, 0.0f, 1.0f);
	float shellProg  = (std::clamp)((materializeProgress - 0.18f) / 0.64f, 0.0f, 1.0f);
	float shieldProg = (std::clamp)((materializeProgress - 0.48f) / 0.52f, 0.0f, 1.0f);

	float spinBoost = 1.0f + (1.0f - materializeProgress) * 5.0f;
	float flicker = 0.5f + 0.5f * std::sin(totalTime_ * 40.0f);
	float flash = (1.0f - materializeProgress) * flicker;

	if (bodyCore_) {
		float s = 0.85f * (0.45f + 0.55f * coreProg);
		bodyCore_->SetDrawRatio(coreProg);
		bodyCore_->SetFillEnabled(coreProg >= 0.72f);
		bodyCore_->SetPosition(myPos);
		bodyCore_->SetRotation({ -totalTime_ * 1.6f * spinBoost, totalTime_ * 1.9f * spinBoost, totalTime_ * 0.8f * spinBoost });
		bodyCore_->SetScale({ s, s, s });
		bodyCore_->SetColor({
			1.0f,
			0.35f * (1.0f - flash) + 0.95f * flash,
			0.65f * (1.0f - flash) + 0.95f * flash,
			0.35f + 0.65f * coreProg
		});
		bodyCore_->Update();
	}

	if (bodyShell_) {
		float s = 0.50f + 0.50f * shellProg;
		bodyShell_->SetDrawRatio(shellProg);
		bodyShell_->SetFillEnabled(shellProg >= 0.75f);
		bodyShell_->SetPosition(myPos);
		bodyShell_->SetRotation({ totalTime_ * 0.7f * spinBoost, totalTime_ * 1.1f * spinBoost, 0.0f });
		bodyShell_->SetScale({ s, s, s });
		bodyShell_->SetColor({
			1.0f,
			0.12f * (1.0f - flash) + 0.90f * flash,
			0.25f * (1.0f - flash) + 0.95f * flash,
			0.30f + 0.70f * shellProg
		});
		bodyShell_->Update();
	}

	// 後半で前面エネルギーシールドを展開
	Vector3 shieldWorldPos = myPos + Vector3{ 0.0f, 0.0f, -1.45f };
	float shieldEase = 1.0f - (1.0f - shieldProg) * (1.0f - shieldProg);
	shieldRotZ_ += 2.8f * dt;
	ringRotZ_ -= 4.2f * dt;

	if (shieldHex_) {
		shieldHex_->SetDrawRatio(shieldProg);
		shieldHex_->SetFillEnabled(shieldProg >= 0.55f);
		shieldHex_->SetPosition(shieldWorldPos);
		shieldHex_->SetRotation({ 0.0f, 0.0f, shieldRotZ_ });
		shieldHex_->SetScale({ shieldEase, shieldEase, shieldEase });
		shieldHex_->SetColor({ 1.0f, 0.18f + 0.45f * flash, 0.28f + 0.45f * flash, shieldProg });
		shieldHex_->SetFillColor({ 1.0f, 0.06f, 0.15f, 0.28f * shieldProg });
		shieldHex_->Update();
	}

	if (shieldStar_) {
		shieldStar_->SetDrawRatio(shieldProg);
		shieldStar_->SetPosition(shieldWorldPos + Vector3{ 0.0f, 0.0f, -0.04f });
		shieldStar_->SetRotation({ 0.0f, 0.0f, -shieldRotZ_ * 1.4f });
		shieldStar_->SetScale({ shieldEase, shieldEase, shieldEase });
		shieldStar_->SetColor({ 1.0f, 0.45f, 0.15f, 0.95f * shieldProg });
		shieldStar_->Update();
	}

	if (shieldOuterRing_) {
		shieldOuterRing_->SetDrawRatio(shieldProg);
		shieldOuterRing_->SetPosition(shieldWorldPos + Vector3{ 0.0f, 0.0f, -0.06f });
		shieldOuterRing_->SetRotation({ 0.0f, 0.0f, ringRotZ_ });
		shieldOuterRing_->SetScale({ shieldEase, shieldEase, shieldEase });
		shieldOuterRing_->SetColor({ 1.0f, 0.20f, 0.55f, shieldProg });
		shieldOuterRing_->Update();
	}
}

void CounterEnemy::DrawSpawningBody(float materializeProgress) {
	if (materializeProgress <= 0.001f) {
		return;
	}
	if (bodyShell_ && bodyShell_->GetDrawRatio() > 0.001f) {
		bodyShell_->Draw();
	}
	if (bodyCore_ && bodyCore_->GetDrawRatio() > 0.001f) {
		bodyCore_->Draw();
	}
	if (shieldHex_ && shieldHex_->GetDrawRatio() > 0.001f) {
		shieldHex_->Draw();
	}
	if (shieldStar_ && shieldStar_->GetDrawRatio() > 0.001f) {
		shieldStar_->Draw();
	}
	if (shieldOuterRing_ && shieldOuterRing_->GetDrawRatio() > 0.001f) {
		shieldOuterRing_->Draw();
	}
}

void CounterEnemy::OnSpawnComplete() {
	EnemyBase::OnSpawnComplete();
	if (bodyShell_) {
		bodyShell_->SetDrawRatio(1.0f);
		bodyShell_->SetFillEnabled(true);
	}
	if (bodyCore_) {
		bodyCore_->SetDrawRatio(1.0f);
		bodyCore_->SetFillEnabled(true);
	}
	if (shieldHex_) {
		shieldHex_->SetDrawRatio(1.0f);
		shieldHex_->SetFillEnabled(true);
	}
	if (shieldStar_) {
		shieldStar_->SetDrawRatio(1.0f);
	}
	if (shieldOuterRing_) {
		shieldOuterRing_->SetDrawRatio(1.0f);
	}
	shieldScale_ = 1.0f;
	UpdateVisuals(0.0f);
}

void CounterEnemy::Draw() {
	if (state_ == EnemyState::kDead) {
		return;
	}

	// 出現演出中・死亡演出中は基底クラスに委譲
	if (state_ == EnemyState::kSpawning || state_ == EnemyState::kDying) {
		EnemyBase::Draw();
		return;
	}

	// 独自の幾何学ワイヤーフレーム本体を描画（色変化が確実に反映される）
	if (bodyShell_) {
		bodyShell_->Draw();
	}
	if (bodyCore_) {
		bodyCore_->Draw();
	}

	// 盾・警告リング・波紋・警告「×」マークの描画
	if (shieldScale_ > 0.02f) {
		if (shieldHex_) {
			shieldHex_->Draw();
		}
		if (shieldStar_) {
			shieldStar_->Draw();
		}
		if (shieldOuterRing_) {
			shieldOuterRing_->Draw();
		}
		if (shieldPulseRing_ && stance_ == Stance::kCounterStance) {
			shieldPulseRing_->Draw();
		}
		if (shieldCross_ && stance_ == Stance::kCounterStance) {
			shieldCross_->Draw();
		}
	}
}

void CounterEnemy::OnCollision() {
	EnemyBase::OnCollision();
}

void CounterEnemy::OnCounterTriggered(const Vector3& bulletPos) {
	if (!IsCountering()) {
		return;
	}

	// 反射フラッシュ演出を開始（跳ね返し弾自体は接触したプレイヤー弾がそのまま赤く反転して飛ぶ）
	reflectFlashTimer_ = (std::max)(0.01f, GlobalVariables::GetInstance()->GetFloatValue("CounterEnemy", "ReflectFlashDuration", kReflectFlashDuration));

	// 弾を弾き返した瞬間の高輝度スパーク＆グリッチ粒子
	Vector3 shieldOrigin = worldTransform_.GetWorldPosition() + Vector3{ 0.0f, 0.0f, -1.7f };
	Vector3 effectPos = (Length(bulletPos - shieldOrigin) < 3.5f) ? bulletPos : shieldOrigin;
	for (int i = 0; i < 16; ++i) {
		float angle = (static_cast<float>(i) / 16.0f) * kTwoPi;
		float speed = 4.0f + Random::RangeFloat(0.0f, 5.0f);
		Vector3 vel = {
			std::cos(angle) * speed,
			std::sin(angle) * speed,
			-3.5f - Random::RangeFloat(0.0f, 2.5f)
		};
		Vector4 col = ((i % 2) == 0)
			? Vector4{ 1.0f, 0.15f, 0.30f, 1.0f } // クリムゾンレッド
			: Vector4{ 1.0f, 1.0f, 1.0f, 1.0f };  // ピュアホワイト
		ParticleManager::GetInstance()->Emit("CircleParticle", effectPos, vel, col, { 0.22f, 0.22f, 0.22f }, 0.30f, 1);
	}

	for (int i = 0; i < 6; ++i) {
		Vector3 boxVel = {
			Random::RangeFloat(-5.0f, 5.0f),
			Random::RangeFloat(-5.0f, 5.0f),
			Random::RangeFloat(-6.0f, -1.0f)
		};
		ParticleManager::GetInstance()->Emit("DigitalGlitchBox", effectPos, boxVel, { 1.0f, 0.25f, 0.45f, 1.0f }, { 0.18f, 0.18f, 0.18f }, 0.28f, 1);
	}
}

bool CounterEnemy::ConsumeCounterShotRequest(Vector3& outOrigin, float& outSpeed) {
	if (shotRequests_.empty()) {
		return false;
	}
	outOrigin = shotRequests_.front().origin;
	outSpeed = shotRequests_.front().speed;
	shotRequests_.pop_front();
	return true;
}

int CounterEnemy::GetScore() const {
	return static_cast<int>(GlobalVariables::GetInstance()->GetIntValue("CounterEnemy", "Score", 400));
}

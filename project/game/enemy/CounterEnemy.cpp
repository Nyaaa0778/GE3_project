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

using namespace MathUtility;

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

	// コライダー設定
	SetShape(ColliderShape::kAABB);
	SetAABB({ kCollisionSize });

	// 本体＆盾のビジュアル初期化（初期スケール1.0で即座に盾展開）
	InitializeVisuals();
}

void CounterEnemy::InitializeVisuals() {
	// 1. 本体外殻（正八面体ワイヤーフレーム）
	bodyShell_ = std::make_unique<WireframeObject>();
	bodyShell_->Initialize();
	bodyShell_->CreateOctahedron(1.05f);
	bodyShell_->SetCamera(camera_);
	bodyShell_->SetColor({ 1.0f, 0.12f, 0.25f, 1.0f });

	// 2. 本体中心核（ボックスワイヤーフレーム）
	bodyCore_ = std::make_unique<WireframeObject>();
	bodyCore_->Initialize();
	bodyCore_->CreateBox({ 0.9f, 0.9f, 0.9f });
	bodyCore_->SetCamera(camera_);
	bodyCore_->SetColor({ 1.0f, 0.35f, 0.55f, 1.0f });

	// 3. 六角形エネルギーシールド（外枠六角形 + 内枠六角形 + 6本の放射スポーク）
	shieldHex_ = std::make_unique<WireframeObject>();
	shieldHex_->Initialize();

	const int kSides = 6;
	const float outerR = 1.75f;
	const float innerR = 1.00f;
	const float twoPi = 2.0f * std::numbers::pi_v<float>;

	std::vector<Vector4> vertices;
	std::vector<uint32_t> indices;
	vertices.reserve(kSides * 2);

	for (int i = 0; i < kSides; ++i) {
		float angle = (static_cast<float>(i) / static_cast<float>(kSides)) * twoPi + std::numbers::pi_v<float> / 6.0f;
		vertices.push_back({ std::cos(angle) * outerR, std::sin(angle) * outerR, 0.0f, 1.0f });
	}
	for (int i = 0; i < kSides; ++i) {
		float angle = (static_cast<float>(i) / static_cast<float>(kSides)) * twoPi + std::numbers::pi_v<float> / 6.0f;
		vertices.push_back({ std::cos(angle) * innerR, std::sin(angle) * innerR, 0.0f, 1.0f });
	}

	for (uint32_t i = 0; i < static_cast<uint32_t>(kSides); ++i) {
		uint32_t next = (i + 1) % static_cast<uint32_t>(kSides);
		indices.push_back(i);
		indices.push_back(next);
		indices.push_back(static_cast<uint32_t>(kSides) + i);
		indices.push_back(static_cast<uint32_t>(kSides) + next);
		indices.push_back(i);
		indices.push_back(static_cast<uint32_t>(kSides) + i);
	}

	shieldHex_->CreateCustomMesh(vertices, indices);
	shieldHex_->SetCamera(camera_);
	shieldHex_->SetColor({ 1.0f, 0.15f, 0.30f, 1.0f });

	// 4. 外周警告リング
	shieldOuterRing_ = std::make_unique<WireframeObject>();
	shieldOuterRing_->Initialize();
	shieldOuterRing_->CreateRing(2.05f, 32, 0);
	shieldOuterRing_->SetCamera(camera_);
	shieldOuterRing_->SetColor({ 1.0f, 0.25f, 0.70f, 0.95f });

	// 出現直後から盾をフル展開
	shieldScale_ = 1.0f;
	shieldRotZ_ = 0.0f;
	ringRotZ_ = 0.0f;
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
		if (distZ <= kEngageDistance && distZ >= -5.0f) {
			isEngaged_ = true;
			engageTimer_ = 0.0f;
			hoverAnchorOffset_.x = std::clamp(myPos.x - playerPos.x, -8.0f, 8.0f);
			hoverAnchorOffset_.y = std::clamp(myPos.y - playerPos.y, -4.0f, 4.0f);
		}
	} else if (isEngaged_) {
		engageTimer_ += dt;

		// プレイヤー前方 kHoverOffsetZ に並走しつつ、左右にゆったり揺れる
		float swayX = std::sin(engageTimer_ * 1.4f) * 3.5f;
		float swayY = std::cos(engageTimer_ * 1.9f) * 1.3f;

		Vector3 targetPos = {
			playerPos.x + hoverAnchorOffset_.x * 0.5f + swayX,
			playerPos.y + hoverAnchorOffset_.y * 0.5f + swayY,
			playerPos.z + kHoverOffsetZ
		};

		float followRate = (std::min)(1.0f, dt * 4.5f);
		worldTransform_.translation = worldTransform_.translation + (targetPos - worldTransform_.translation) * followRate;

		if (stance_ == Stance::kCounterStance) {
			worldTransform_.rotation.y *= (1.0f - (std::min)(1.0f, dt * 8.0f));
			worldTransform_.rotation.x *= (1.0f - (std::min)(1.0f, dt * 8.0f));
		} else {
			worldTransform_.rotation.y += 2.2f * dt;
		}

		// 一定時間経過したら離脱フェーズへ
		if (engageTimer_ >= kMaxEngageTime) {
			isEngaged_ = false;
			isRetreating_ = true;
		}
	} else if (isRetreating_) {
		worldTransform_.translation.y += 2.5f * dt;
		if (myPos.z < playerPos.z - 15.0f) {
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
		// カウンター構え中：盾の縁から赤いエネルギー粒子がゆらめく
		if (Random::RangeInt(0, 3) == 0) {
			Vector3 shieldPos = worldTransform_.GetWorldPosition() + Vector3{ 0.0f, 0.0f, -1.5f };
			float angle = Random::RangeFloat(0.0f, 6.2831853f);
			Vector3 pPos = shieldPos + Vector3{ std::cos(angle) * 1.65f, std::sin(angle) * 1.65f, 0.0f };
			Vector3 vel = { std::cos(angle) * 1.2f, std::sin(angle) * 1.2f, -1.5f };
			ParticleManager::GetInstance()->Emit(
				"CircleParticle", pPos, vel,
				{ 1.0f, 0.15f, 0.30f, 0.85f }, { 0.13f, 0.13f, 0.13f }, 0.22f, 1);
		}

		// 一定時間カウンター待ちしたら、プレイヤーへ攻撃するため盾を解除する！
		if (stanceTimer_ >= kCounterWaitDuration) {
			stance_ = Stance::kAttackOpen;
			stanceTimer_ = 0.0f;
			hasFiredInCurrentOpen_ = false;

			// 盾解除の瞬間：シアン粒子が外へ弾け「今だ！撃てる！」を明示
			Vector3 myPos = worldTransform_.GetWorldPosition();
			for (int i = 0; i < 10; ++i) {
				float angle = (static_cast<float>(i) / 10.0f) * 6.2831853f;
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
				float angle = Random::RangeFloat(0.0f, 6.2831853f);
				float r = 1.8f;
				Vector3 offset = { std::cos(angle) * r, std::sin(angle) * r, -0.8f };
				Vector3 vel = { -offset.x * 3.0f, -offset.y * 3.0f, 0.0f };
				ParticleManager::GetInstance()->Emit(
					"CircleParticle", myPos + offset, vel,
					{ 1.0f, 0.90f, 0.20f, 0.95f }, { 0.15f, 0.15f, 0.15f }, 0.22f, 1);
			}

			// チャージ完了：プレイヤーへ向けて攻撃弾を発射！
			if (stanceTimer_ >= kAttackChargeTime) {
				hasFiredInCurrentOpen_ = true;
				Vector3 muzzlePos = worldTransform_.GetWorldPosition() + Vector3{ 0.0f, 0.0f, -1.4f };
				shotRequests_.push_back({ muzzlePos, kAttackBulletSpeed });

				// 発射マズルフラッシュ粒子
				for (int i = 0; i < 8; ++i) {
					float angle = (static_cast<float>(i) / 8.0f) * 6.2831853f;
					Vector3 vel = { std::cos(angle) * 3.5f, std::sin(angle) * 3.5f, -3.0f };
					ParticleManager::GetInstance()->Emit(
						"CircleParticle", muzzlePos, vel,
						{ 1.0f, 0.85f, 0.20f, 1.0f }, { 0.20f, 0.20f, 0.20f }, 0.22f, 1);
				}
			}
		}

		// 攻撃後の隙が終わったら再び盾を展開してカウンター待ちへ戻る！
		if (stanceTimer_ >= kAttackOpenDuration) {
			stance_ = Stance::kCounterStance;
			stanceTimer_ = 0.0f;

			// 盾再展開の瞬間：赤いリング状スパークで「またカウンター状態に入った！」を通知
			Vector3 shieldPos = worldTransform_.GetWorldPosition() + Vector3{ 0.0f, 0.0f, -1.5f };
			for (int i = 0; i < 12; ++i) {
				float angle = (static_cast<float>(i) / 12.0f) * 6.2831853f;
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
		float shellScale = (reflectFlashTimer_ > 0.0f) ? (1.0f + 0.25f * (reflectFlashTimer_ / kReflectFlashDuration)) : 1.0f;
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
	float pulse = 0.5f + 0.5f * std::sin(totalTime_ * 12.0f);
	Vector4 hexColor = { 1.0f, 0.10f + 0.12f * pulse, 0.25f + 0.35f * pulse, 1.0f };
	Vector4 ringColor = { 1.0f, 0.25f, 0.75f, 0.95f };

	if (stance_ == Stance::kCounterStance) {
		shieldRotZ_ += 1.8f * dt;
		ringRotZ_ -= 3.2f * dt;
	} else {
		shieldRotZ_ += 4.0f * dt;
		ringRotZ_ -= 4.0f * dt;
		hexColor = { 0.2f, 0.9f, 1.0f, 0.6f };
		ringColor = { 0.2f, 0.9f, 1.0f, 0.6f };
	}

	// カウンター発動瞬間：純白フラッシュ＆バウンス拡大！
	float bounceBoost = 0.0f;
	if (reflectFlashTimer_ > 0.0f) {
		float flashT = reflectFlashTimer_ / kReflectFlashDuration;
		bounceBoost = 0.40f * flashT;
		hexColor = { 1.0f, 1.0f, 1.0f, 1.0f };
		ringColor = { 1.0f, 0.95f, 0.60f, 1.0f };
	}

	shieldScale_ += (targetScale - shieldScale_) * (std::min)(1.0f, dt * 18.0f);
	float finalScale = (std::max)(0.0f, shieldScale_ + bounceBoost);

	Vector3 shieldWorldPos = myPos + Vector3{ 0.0f, 0.0f, -1.5f };

	if (shieldHex_) {
		shieldHex_->SetPosition(shieldWorldPos);
		shieldHex_->SetRotation({ 0.0f, 0.0f, shieldRotZ_ });
		shieldHex_->SetScale({ finalScale, finalScale, finalScale });
		shieldHex_->SetColor(hexColor);
		shieldHex_->Update();
	}

	if (shieldOuterRing_) {
		shieldOuterRing_->SetPosition(shieldWorldPos);
		shieldOuterRing_->SetRotation({ 0.0f, 0.0f, ringRotZ_ });
		shieldOuterRing_->SetScale({ finalScale, finalScale, finalScale });
		shieldOuterRing_->SetColor(ringColor);
		shieldOuterRing_->Update();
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

void CounterEnemy::Draw() {
	if (state_ == EnemyState::kDead) {
		return;
	}

	// 死亡演出中は基底クラスのグリッチ描画に任せる
	if (state_ == EnemyState::kDying) {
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

	// 盾・警告リングの描画
	if (shieldScale_ > 0.02f) {
		if (shieldHex_) {
			shieldHex_->Draw();
		}
		if (shieldOuterRing_) {
			shieldOuterRing_->Draw();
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
	reflectFlashTimer_ = kReflectFlashDuration;

	// 弾を弾き返した瞬間の高輝度スパーク＆グリッチ粒子
	Vector3 shieldOrigin = worldTransform_.GetWorldPosition() + Vector3{ 0.0f, 0.0f, -1.7f };
	Vector3 effectPos = (Length(bulletPos - shieldOrigin) < 3.5f) ? bulletPos : shieldOrigin;
	for (int i = 0; i < 16; ++i) {
		float angle = (static_cast<float>(i) / 16.0f) * 6.2831853f;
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

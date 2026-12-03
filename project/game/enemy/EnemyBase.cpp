#include "EnemyBase.h"
#include "Object3d.h"
#include "WireframeObject.h"
#include "Camera.h"
#include "TimeManager.h"
#include "Random.h"
#include "ParticleManager.h"
#include "MathUtility.h"
#include "GlobalVariables.h"
#include <cassert>
#include <array>
#include <vector>
#include <cmath>
#include <algorithm>
#include <numbers>

using namespace MyEngine;

using namespace MathUtility;

namespace {
	constexpr float kPi = std::numbers::pi_v<float>;
	constexpr float kTwoPi = 2.0f * std::numbers::pi_v<float>;
}

EnemyBase::EnemyBase() = default;
EnemyBase::~EnemyBase() = default;

void EnemyBase::Initialize(Object3d* model, Camera* camera, const Vector3& pos) {
	model_ = model;
	camera_ = camera;

	// 敵共通パラメータを登録
	GlobalVariables* gv = GlobalVariables::GetInstance();
	gv->CreateGroup("EnemyCommon");
	gv->AddItem("EnemyCommon", "SpawnWarningDuration", kSpawnWarningDuration);
	gv->AddItem("EnemyCommon", "SpawnMaterializeDuration", kSpawnMaterializeDuration);
	gv->AddItem("EnemyCommon", "DeathDuration", kDeathDuration);
	gv->AddItem("EnemyCommon", "BaseScore", 100);

	// トランスフォームの初期化
	worldTransform_.Initialize();
	worldTransform_.translation = pos;
	baseScale_ = worldTransform_.scale;

	// 出現演出（警告 ➔ 徐々に生成）から開始
	state_ = EnemyState::kSpawning;
	spawnTimer_ = 0.0f;
	spawnDelay_ = 0.0f;
	warningScale_ = 1.0f;
	isSpawnScaleCaptured_ = false;
	isWarningVisible_ = false;

	hasGivenScore_ = false;
	isKilledByPlayerBullet_ = false;
	deathTimer_ = 0.0f;
	glitchFrameCount_ = 0;

	if (model_) {
		model_->SetCamera(camera_);
	}

	// デフォルトの黒面塗りつぶしワイヤーフレーム本体を生成
	wireframeBody_ = std::make_unique<WireframeObject>();
	wireframeBody_->Initialize();
	wireframeBody_->CreateOctahedron(0.85f);
	wireframeBody_->SetCamera(camera_);
	wireframeBody_->SetColor(wireframeColor_);
	wireframeBody_->SetFillEnabled(true);
	wireframeBody_->SetFillColor({ 0.0f, 0.0f, 0.0f, 1.0f });
	wireframeBody_->GetWorldTransform().parent = &worldTransform_;

	// 出現位置の3D警告マーカーを初期化
	InitializeWarningMarker();
}

void EnemyBase::InitializeWarningMarker() {
	const float twoPi = 2.0f * std::numbers::pi_v<float>;

	// 1. 警告トライアングル（外枠＋内枠の二重正三角形＋半透明の赤い警告面）
	warningTriangle_ = std::make_unique<WireframeObject>();
	warningTriangle_->Initialize();
	{
		const float outerR = 1.60f;
		const float innerR = 1.32f;
		std::vector<Vector4> verts;
		std::vector<uint32_t> lineIndices;
		std::vector<uint32_t> fillIndices;

		// 外周3頂点 (頂点を真上に配置: 90度, 210度, 330度)
		for (int i = 0; i < 3; ++i) {
			float angle = std::numbers::pi_v<float> * 0.5f + (static_cast<float>(i) / 3.0f) * twoPi;
			verts.push_back({ std::cos(angle) * outerR, std::sin(angle) * outerR, 0.0f, 1.0f });
		}
		// 内周3頂点
		for (int i = 0; i < 3; ++i) {
			float angle = std::numbers::pi_v<float> * 0.5f + (static_cast<float>(i) / 3.0f) * twoPi;
			verts.push_back({ std::cos(angle) * innerR, std::sin(angle) * innerR, 0.0f, 1.0f });
		}

		// 外枠・内枠のライン
		lineIndices = {
			0, 1,  1, 2,  2, 0,
			3, 4,  4, 5,  5, 3
		};
		// 警告三角形の面（両面から見えるよう表裏登録）
		fillIndices = {
			0, 1, 2,
			0, 2, 1
		};

		warningTriangle_->CreateCustomMesh(verts, lineIndices, fillIndices);
	}
	warningTriangle_->SetCamera(camera_);
	warningTriangle_->SetBlendMode(BlendMode::kAdd);
	warningTriangle_->SetColor({ 1.0f, 0.18f, 0.10f, 1.0f });
	warningTriangle_->SetFillEnabled(true);
	warningTriangle_->SetFillScale(1.0f);
	warningTriangle_->SetFillColor({ 1.0f, 0.08f, 0.05f, 0.24f });

	// 2. 中央の警告「！」マーク（上の縦バー＋下のドット）
	warningExclamation_ = std::make_unique<WireframeObject>();
	warningExclamation_->Initialize();
	{
		// 上の縦バー（やや上太りの台形）
		const float topW = 0.15f;
		const float botW = 0.09f;
		const float barTop = 0.72f;
		const float barBot = -0.10f;
		// 下のドット（正方形）
		const float dotW = 0.11f;
		const float dotTop = -0.28f;
		const float dotBot = -0.50f;

		std::vector<Vector4> verts = {
			// 縦バー (0..3)
			{ -topW, barTop, -0.02f, 1.0f },
			{  topW, barTop, -0.02f, 1.0f },
			{  botW, barBot, -0.02f, 1.0f },
			{ -botW, barBot, -0.02f, 1.0f },
			// ドット (4..7)
			{ -dotW, dotTop, -0.02f, 1.0f },
			{  dotW, dotTop, -0.02f, 1.0f },
			{  dotW, dotBot, -0.02f, 1.0f },
			{ -dotW, dotBot, -0.02f, 1.0f },
		};
		std::vector<uint32_t> lineIndices = {
			0, 1,  1, 2,  2, 3,  3, 0,
			4, 5,  5, 6,  6, 7,  7, 4
		};
		std::vector<uint32_t> fillIndices = {
			0, 1, 2,  0, 2, 3,
			0, 2, 1,  0, 3, 2,
			4, 5, 6,  4, 6, 7,
			4, 6, 5,  4, 7, 6
		};
		warningExclamation_->CreateCustomMesh(verts, lineIndices, fillIndices);
	}
	warningExclamation_->SetCamera(camera_);
	warningExclamation_->SetBlendMode(BlendMode::kAdd);
	warningExclamation_->SetColor({ 1.0f, 0.85f, 0.20f, 1.0f });
	warningExclamation_->SetFillEnabled(true);
	warningExclamation_->SetFillScale(1.0f);
	warningExclamation_->SetFillColor({ 1.0f, 0.75f, 0.15f, 0.85f });

	// 3. 外周の収束ターゲットリング（切れ目のある円弧＋4方向クロス目盛り）
	warningRing_ = std::make_unique<WireframeObject>();
	warningRing_->Initialize();
	{
		const float r = 2.05f;
		const float tickIn = 1.72f;
		const float tickOut = 2.38f;
		const int segments = 4;
		const int subdiv = 6;
		std::vector<Vector4> verts;
		std::vector<uint32_t> indices;

		const float segAngle = twoPi / static_cast<float>(segments);
		const float arcAngle = segAngle * 0.62f;

		for (int s = 0; s < segments; ++s) {
			float startAngle = static_cast<float>(s) * segAngle + segAngle * 0.19f;
			uint32_t base = static_cast<uint32_t>(verts.size());
			for (int i = 0; i <= subdiv; ++i) {
				float a = startAngle + arcAngle * (static_cast<float>(i) / static_cast<float>(subdiv));
				verts.push_back({ std::cos(a) * r, std::sin(a) * r, 0.0f, 1.0f });
				if (i > 0) {
					indices.push_back(base + i - 1);
					indices.push_back(base + i);
				}
			}
		}

		// 4方向の照準ティック
		for (int s = 0; s < 4; ++s) {
			float a = static_cast<float>(s) * (twoPi * 0.25f);
			uint32_t base = static_cast<uint32_t>(verts.size());
			verts.push_back({ std::cos(a) * tickIn, std::sin(a) * tickIn, 0.0f, 1.0f });
			verts.push_back({ std::cos(a) * tickOut, std::sin(a) * tickOut, 0.0f, 1.0f });
			indices.push_back(base);
			indices.push_back(base + 1);
		}

		warningRing_->CreateCustomMesh(verts, indices);
	}
	warningRing_->SetCamera(camera_);
	warningRing_->SetBlendMode(BlendMode::kAdd);
	warningRing_->SetColor({ 1.0f, 0.35f, 0.12f, 0.95f });
}

float EnemyBase::GetMaterializeProgress() const {
	if (state_ == EnemyState::kAlive || state_ == EnemyState::kDying) {
		return 1.0f;
	}
	if (state_ == EnemyState::kDead) {
		return 0.0f;
	}
	float warningDur = (std::max)(0.05f, GlobalVariables::GetInstance()->GetFloatValue("EnemyCommon", "SpawnWarningDuration", kSpawnWarningDuration));
	float matDur = (std::max)(0.05f, GlobalVariables::GetInstance()->GetFloatValue("EnemyCommon", "SpawnMaterializeDuration", kSpawnMaterializeDuration));
	float activeTime = spawnTimer_ - spawnDelay_;
	if (activeTime <= warningDur) {
		return 0.0f;
	}
	return (std::clamp)((activeTime - warningDur) / matDur, 0.0f, 1.0f);
}

int EnemyBase::GetScore() const {
	return static_cast<int>(GlobalVariables::GetInstance()->GetIntValue("EnemyCommon", "BaseScore", 100));
}

void EnemyBase::Update() {
	if (state_ == EnemyState::kSpawning) {
		UpdateSpawn();
		return;
	}
	if (state_ == EnemyState::kDying) {
		UpdateDeath();
		return;
	}

	worldTransform_.UpdateMatrix();
	if (wireframeBody_) {
		wireframeBody_->Update();
	}
}

void EnemyBase::UpdateSpawn() {
	// 初回フレームで外部設定された最終スケール（レベルデータの scaling 等）を記憶
	if (!isSpawnScaleCaptured_) {
		baseScale_ = worldTransform_.scale;
		isSpawnScaleCaptured_ = true;
	}

	float dt = TimeManager::GetInstance()->GetDeltaTime();
	spawnTimer_ += dt;

	float activeTime = spawnTimer_ - spawnDelay_;
	if (activeTime < 0.0f) {
		// ディレイ待機中はまだ何も出さない
		isWarningVisible_ = false;
		worldTransform_.UpdateMatrix();
		return;
	}

	Vector3 spawnPos = worldTransform_.translation;

	// カメラに正対するための回転（ビルボード姿勢）を計算
	Vector3 billboardRot = { 0.0f, 0.0f, 0.0f };
	if (camera_) {
		Vector3 camPos = {
			camera_->matWorld.m[3][0],
			camera_->matWorld.m[3][1],
			camera_->matWorld.m[3][2]
		};
		Vector3 toEnemy = {
			spawnPos.x - camPos.x,
			spawnPos.y - camPos.y,
			spawnPos.z - camPos.z
		};
		float distXZ = std::sqrt(toEnemy.x * toEnemy.x + toEnemy.z * toEnemy.z);
		if (distXZ > 0.001f || std::abs(toEnemy.y) > 0.001f) {
			billboardRot.y = std::atan2(toEnemy.x, toEnemy.z);
			billboardRot.x = std::atan2(-toEnemy.y, (std::max)(0.001f, distXZ));
		}
	}

	// ----------------------------------------------------
	// フェーズ1: 警告マーカー表示 (0.0s ～ kSpawnWarningDuration)
	// フェーズ2: 敵本体の漸進生成 (kSpawnWarningDuration ～ 合計時間)
	// ----------------------------------------------------
	float matProgress = GetMaterializeProgress();

	// 警告マーカーは警告フェーズ中 + 生成フェーズ前半（0.0～0.45）でフェードアウト
	if (matProgress < 0.45f) {
		isWarningVisible_ = true;

		float warningDur = (std::max)(0.05f, GlobalVariables::GetInstance()->GetFloatValue("EnemyCommon", "SpawnWarningDuration", kSpawnWarningDuration));
		float warnT = (std::clamp)(activeTime / warningDur, 0.0f, 1.0f);
		float fadeOutT = (matProgress > 0.0f) ? (matProgress / 0.45f) : 0.0f;
		float alphaMult = 1.0f - fadeOutT * fadeOutT;

		// 出現直後（0.0～0.22）に外側からキュッとロックオン収束（敵サイズに馴染むコンパクトな大きさ）
		constexpr float kBaseMarkerScale = 0.58f;
		float markerBase = warningScale_ * kBaseMarkerScale;
		float lockInT = (std::clamp)(warnT / 0.22f, 0.0f, 1.0f);
		float lockInEase = 1.0f - (1.0f - lockInT) * (1.0f - lockInT) * (1.0f - lockInT);
		float triScale = markerBase * (1.45f - 0.45f * lockInEase) * (1.0f + 0.25f * fadeOutT);

		// 緊張感のあるアラート点滅（ストロボ）
		float strobe = 0.55f + 0.45f * std::sin(activeTime * 34.0f);
		float rapidPulse = 0.5f + 0.5f * std::sin(activeTime * 20.0f);

		if (warningTriangle_) {
			warningTriangle_->SetPosition(spawnPos);
			warningTriangle_->SetRotation(billboardRot);
			warningTriangle_->SetScale({ triScale, triScale, triScale });
			warningTriangle_->SetColor({ 1.0f, 0.14f + 0.22f * strobe, 0.08f, alphaMult });
			warningTriangle_->SetFillColor({ 1.0f, 0.06f, 0.04f, 0.22f * strobe * alphaMult });
			warningTriangle_->Update();
		}

		if (warningExclamation_) {
			float exScale = triScale * (0.94f + 0.10f * strobe);
			warningExclamation_->SetPosition(spawnPos);
			warningExclamation_->SetRotation(billboardRot);
			warningExclamation_->SetScale({ exScale, exScale, exScale });
			warningExclamation_->SetColor({ 1.0f, 0.80f + 0.20f * strobe, 0.20f + 0.50f * strobe, alphaMult });
			warningExclamation_->SetFillColor({ 1.0f, 0.65f + 0.30f * strobe, 0.12f, 0.85f * strobe * alphaMult });
			warningExclamation_->Update();
		}

		if (warningRing_) {
			// 外周リングは高速回転しながら出現位置へ収束し続ける
			float ringPulse = std::fmod(activeTime * 2.4f, 1.0f);
			float ringScale = markerBase * (1.25f - 0.50f * ringPulse) * (1.0f + 0.30f * fadeOutT);
			Vector3 ringRot = billboardRot;
			ringRot.z = activeTime * 3.8f;
			warningRing_->SetPosition(spawnPos);
			warningRing_->SetRotation(ringRot);
			warningRing_->SetScale({ ringScale, ringScale, ringScale });
			warningRing_->SetColor({ 1.0f, 0.30f + 0.35f * rapidPulse, 0.10f, (0.35f + 0.65f * (1.0f - ringPulse)) * alphaMult });
			warningRing_->Update();
		}

		// 警告フェーズ中：赤い警告スパークが周囲から集まり始める
		if (matProgress <= 0.0f && Random::RangeInt(0, 2) == 0) {
			float theta = Random::RangeFloat(0.0f, kTwoPi);
			float phi = Random::RangeFloat(0.0f, kPi);
			float rad = (1.1f + Random::RangeFloat(0.0f, 0.9f)) * warningScale_;
			Vector3 offset = {
				rad * std::sin(phi) * std::cos(theta),
				rad * std::cos(phi),
				rad * std::sin(phi) * std::sin(theta)
			};
			Vector3 vel = offset * -2.2f;
			Vector4 col = (Random::RangeInt(0, 1) == 0)
				? Vector4{ 1.0f, 0.20f, 0.12f, 0.90f }
				: Vector4{ 1.0f, 0.72f, 0.15f, 0.90f };
			ParticleManager::GetInstance()->Emit("CircleParticle", spawnPos + offset, vel, col, { 0.14f, 0.14f, 0.14f }, 0.32f, 1);
		}
	} else {
		isWarningVisible_ = false;
	}

	// ----------------------------------------------------
	// 敵本体の漸進生成（マテリアライズ）更新
	// ----------------------------------------------------
	if (matProgress > 0.0f) {
		// スケールを 0.45 ➔ 1.0 へ滑らかに展開（序盤にわずかなデジタル伸縮ノイズ）
		float easeOut = 1.0f - (1.0f - matProgress) * (1.0f - matProgress) * (1.0f - matProgress);
		float scaleFactor = 0.45f + 0.55f * easeOut;
		float glitchAmp = (1.0f - matProgress) * 0.14f;
		worldTransform_.scale = {
			baseScale_.x * (scaleFactor + Random::RangeFloat(-glitchAmp, glitchAmp)),
			baseScale_.y * scaleFactor,
			baseScale_.z * (scaleFactor + Random::RangeFloat(-glitchAmp, glitchAmp))
		};
		worldTransform_.UpdateMatrix();

		// 周囲から中心へ収束するデジタル生成パーティクル
		for (int i = 0; i < 2; ++i) {
			float theta = Random::RangeFloat(0.0f, kTwoPi);
			float phi = Random::RangeFloat(0.0f, kPi);
			float rad = (1.5f + Random::RangeFloat(0.0f, 1.8f)) * warningScale_;
			Vector3 offset = {
				rad * std::sin(phi) * std::cos(theta),
				rad * std::cos(phi),
				rad * std::sin(phi) * std::sin(theta)
			};
			Vector3 vel = offset * -3.0f;
			Vector4 col = (i == 0)
				? Vector4{ wireframeColor_.x, wireframeColor_.y, wireframeColor_.z, 0.95f }
				: Vector4{ 0.25f, 0.95f, 1.0f, 0.90f };
			ParticleManager::GetInstance()->Emit("CircleParticle", spawnPos + offset, vel, col, { 0.13f, 0.13f, 0.13f }, 0.30f, 1);
		}

		if (Random::RangeInt(0, 2) == 0) {
			Vector3 offset = {
				Random::RangeFloat(-1.2f, 1.2f) * warningScale_,
				Random::RangeFloat(-1.2f, 1.2f) * warningScale_,
				Random::RangeFloat(-1.2f, 1.2f) * warningScale_
			};
			Vector3 vel = offset * -2.2f;
			ParticleManager::GetInstance()->Emit("DigitalGlitchBox", spawnPos + offset, vel, { 1.0f, 0.45f, 0.25f, 0.9f }, { 0.14f, 0.14f, 0.14f }, 0.28f, 1);
		}

		// 各敵固有の漸進生成ビジュアル更新
		UpdateSpawnVisuals(matProgress, dt);
	} else {
		worldTransform_.UpdateMatrix();
		UpdateSpawnVisuals(0.0f, dt);
	}

	// ----------------------------------------------------
	// 生成完了 ➔ 通常生存状態 (kAlive) へ移行！
	// ----------------------------------------------------
	float warningDur = (std::max)(0.05f, GlobalVariables::GetInstance()->GetFloatValue("EnemyCommon", "SpawnWarningDuration", kSpawnWarningDuration));
	float matDur = (std::max)(0.05f, GlobalVariables::GetInstance()->GetFloatValue("EnemyCommon", "SpawnMaterializeDuration", kSpawnMaterializeDuration));
	if (activeTime >= warningDur + matDur) {
		worldTransform_.scale = baseScale_;
		worldTransform_.UpdateMatrix();
		isWarningVisible_ = false;
		state_ = EnemyState::kAlive;
		OnSpawnComplete();

		// 実体化完了の小規模バースト粒子（パッと出現完了を明示）
		for (int i = 0; i < 8; ++i) {
			float angle = (static_cast<float>(i) / 8.0f) * kTwoPi;
			float speed = 2.5f + Random::RangeFloat(0.0f, 2.5f);
			float pitch = Random::RangeFloat(-0.7f, 0.7f);
			Vector3 vel = {
				std::cos(angle) * std::cos(pitch) * speed,
				std::sin(pitch) * speed,
				std::sin(angle) * std::cos(pitch) * speed
			};
			Vector4 col = ((i % 2) == 0)
				? Vector4{ 1.0f, 1.0f, 1.0f, 0.95f }
				: wireframeColor_;
			ParticleManager::GetInstance()->Emit("CircleParticle", spawnPos, vel, col, { 0.16f, 0.16f, 0.16f }, 0.30f, 1);
		}
	}
}

void EnemyBase::UpdateSpawnVisuals(float materializeProgress, float dt) {
	if (!wireframeBody_) {
		return;
	}

	wireframeBody_->SetDrawRatio(materializeProgress);
	// 序盤〜中盤はホログラムワイヤー状態、終盤（72%以降）で黒面が実体化
	wireframeBody_->SetFillEnabled(materializeProgress >= 0.72f);

	if (materializeProgress > 0.0f) {
		float spinBoost = 1.0f + (1.0f - materializeProgress) * 5.0f;
		auto& tf = wireframeBody_->GetWorldTransform();
		tf.rotation.y += 1.4f * spinBoost * dt;
		tf.rotation.x += 0.9f * spinBoost * dt;

		// ホログラム明滅カラー（白/シアン ➔ 本体色へ収束）
		float flicker = 0.5f + 0.5f * std::sin(spawnTimer_ * 42.0f);
		float flash = (1.0f - materializeProgress) * flicker;
		Vector4 col = {
			wireframeColor_.x * (1.0f - flash) + 1.0f * flash,
			wireframeColor_.y * (1.0f - flash) + 0.85f * flash,
			wireframeColor_.z * (1.0f - flash) + 0.95f * flash,
			0.35f + 0.65f * materializeProgress
		};
		wireframeBody_->SetColor(col);
		wireframeBody_->Update();
	}
}

void EnemyBase::DrawSpawningBody(float materializeProgress) {
	if (materializeProgress <= 0.001f || !wireframeBody_) {
		return;
	}
	wireframeBody_->Draw();
}

void EnemyBase::OnSpawnComplete() {
	if (wireframeBody_) {
		wireframeBody_->SetDrawRatio(1.0f);
		wireframeBody_->SetFillEnabled(true);
		wireframeBody_->SetColor(wireframeColor_);
		wireframeBody_->Update();
	}
}

void EnemyBase::DrawWarningMarker() {
	if (!isWarningVisible_) {
		return;
	}
	if (warningRing_) {
		warningRing_->Draw();
	}
	if (warningTriangle_) {
		warningTriangle_->Draw();
	}
	if (warningExclamation_) {
		warningExclamation_->Draw();
	}
}

void EnemyBase::UpdateDeath() {
	float dt = TimeManager::GetInstance()->GetDeltaTime();
	deathTimer_ += dt;
	glitchFrameCount_++;

	float deathDur = (std::max)(0.05f, GlobalVariables::GetInstance()->GetFloatValue("EnemyCommon", "DeathDuration", kDeathDuration));
	float progress = deathTimer_ / deathDur;
	if (progress >= 1.0f) {
		state_ = EnemyState::kDead;
		return;
	}

	// 1. 位置ジッター（RGBズレ・ブレ表現）
	float jitterAmp = (1.0f - progress * 0.5f) * 0.25f;
	worldTransform_.translation = {
		deathBasePos_.x + Random::RangeFloat(-jitterAmp, jitterAmp),
		deathBasePos_.y + Random::RangeFloat(-jitterAmp, jitterAmp),
		deathBasePos_.z + Random::RangeFloat(-jitterAmp, jitterAmp)
	};

	// 2. スケールの走査線変形（Y軸が急速に薄くなり、X/Zがノイズ伸縮）
	float scaleY = baseScale_.y * (1.0f - progress);
	float scaleNoiseX = 1.0f + Random::RangeFloat(-0.3f, 0.4f);
	float scaleNoiseZ = 1.0f + Random::RangeFloat(-0.3f, 0.4f);
	worldTransform_.scale = {
		baseScale_.x * scaleNoiseX,
		scaleY,
		baseScale_.z * scaleNoiseZ
	};

	// 3. デジタルブロック（キューブ）粒子の放出
	int emitCount = Random::RangeInt(1, 3);
	for (int i = 0; i < emitCount; ++i) {
		Vector3 particlePos = {
			deathBasePos_.x + Random::RangeFloat(-baseScale_.x * 0.6f, baseScale_.x * 0.6f),
			deathBasePos_.y + Random::RangeFloat(-baseScale_.y * 0.6f, baseScale_.y * 0.6f),
			deathBasePos_.z + Random::RangeFloat(-baseScale_.z * 0.6f, baseScale_.z * 0.6f)
		};
		// 四方へ拡散しつつ少し上へ浮遊
		Vector3 vel = {
			Random::RangeFloat(-3.5f, 3.5f),
			Random::RangeFloat(1.0f, 4.0f),
			Random::RangeFloat(-3.5f, 3.5f)
		};
		// シアン、マゼンタ、ホワイト、ネオンブルー
		static const std::array<Vector4, 4> kGlitchColors = {
			Vector4{ 0.0f, 1.0f, 1.0f, 1.0f }, // シアン
			Vector4{ 1.0f, 0.0f, 0.8f, 1.0f }, // マゼンタ
			Vector4{ 1.0f, 1.0f, 1.0f, 1.0f }, // 白
			Vector4{ 0.2f, 0.8f, 1.0f, 1.0f }  // ネオンブルー
		};
		Vector4 color = kGlitchColors[Random::RangeInt(0, static_cast<int>(kGlitchColors.size()) - 1)];
		float boxSize = Random::RangeFloat(0.12f, 0.25f);
		Vector3 pScale = { boxSize, boxSize, boxSize };
		float lifeTime = Random::RangeFloat(0.3f, 0.6f);

		ParticleManager::GetInstance()->Emit("DigitalGlitchBox", particlePos, vel, color, pScale, lifeTime, 1);
	}

	worldTransform_.UpdateMatrix();
	if (wireframeBody_) {
		wireframeBody_->Update();
	}
}

void EnemyBase::Draw() {
	if (state_ == EnemyState::kDead) {
		return;
	}

	if (state_ == EnemyState::kSpawning) {
		float matProgress = GetMaterializeProgress();
		if (matProgress > 0.001f) {
			DrawSpawningBody(matProgress);
		}
		DrawWarningMarker();
		return;
	}

	if (!wireframeBody_) {
		return;
	}

	if (state_ == EnemyState::kDying) {
		// グリッチ点滅カラーの適用（面は黒のまま、エッジが激しく点滅）
		static const std::array<Vector4, 5> kFlickerColors = {
			Vector4{ 0.0f, 1.0f, 1.0f, 1.0f }, // シアン
			Vector4{ 1.0f, 0.1f, 0.7f, 1.0f }, // マゼンタ
			Vector4{ 1.0f, 1.0f, 1.0f, 1.0f }, // 純白
			Vector4{ 1.0f, 1.0f, 0.2f, 1.0f }, // イエロー
			Vector4{ 0.0f, 0.8f, 1.0f, 1.0f }  // ネオンブルー
		};

		Vector4 glitchColor = kFlickerColors[glitchFrameCount_ % kFlickerColors.size()];
		wireframeBody_->SetColor(glitchColor);
		wireframeBody_->Draw();
		wireframeBody_->SetColor(wireframeColor_);
		return;
	}

	wireframeBody_->Draw();
}

void EnemyBase::OnCollision() {
	if (state_ != EnemyState::kAlive) return;

	// 被弾時に死亡演出（kDying）に移行
	state_ = EnemyState::kDying;
	deathTimer_ = 0.0f;
	glitchFrameCount_ = 0;
	deathBasePos_ = worldTransform_.GetWorldPosition();
	baseScale_ = worldTransform_.scale;
}

Vector3 EnemyBase::GetWorldPosition() {
	return worldTransform_.GetWorldPosition();
}


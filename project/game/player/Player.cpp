#include "Player.h"

#include <cassert>
#include <algorithm>
#include "Camera.h"

#include <MyEngine.h>
#include <MathUtility.h>

#include "Plane.h"
#include "Primitive.h"
#include "IPlayerBullet.h"
#include "NormalPlayerBullet.h"
#include "HomingPlayerBullet.h"
#include "IPlayerState.h"
#include "PlayerIdleState.h"
#include "PlayerMoveState.h"
#include "PlayerDeathState.h"
#include "LockOn.h"
#include "EnemyBase.h"
#include "Logger.h"
#include "Random.h"
#include "ParticleManager.h"
#include "TextureManager.h"
#include "WireframeObject.h"
#include "TimeManager.h"
#include <cmath>
#include <numbers>
#include <unordered_set>

using namespace MyEngine;

using namespace MathUtility;

Player::Player() = default;

Player::~Player() = default;

void Player::Initialize(const Vector3& initialPos, Camera* camera) {

	// ------------------------------------
	// 本体
	// ------------------------------------

	// nullチェック
	assert(camera);

	// トランスフォームの初期化
	worldTransform_.Initialize();
	worldTransform_.translation = initialPos;

	// 初期ステートは待機状態
	ChangeState(std::make_unique<PlayerIdleState>());

	// ------------------------------------
	// カメラ
	// ------------------------------------

	// カメラを保持
	camera_ = camera;

	// ------------------------------------
	// 照準
	// ------------------------------------

	reticle_ = std::make_unique<Reticle>();
	reticle_->Initialize(camera_);
	reticle_->Update(worldTransform_);
	isReticleVisible_ = false;

	// 調整パラメータの登録と適用
	RegisterGlobalVariables();
	ApplyGlobalVariables();

	// コライダーの初期設定
	SetShape(ColliderShape::kSphere);
	SetSphere({ collisionRadius_ });

	// 前フレームのワールド座標の初期化
	prevWorldPos_ = worldTransform_.GetWorldPosition();

	// HPの初期化
	hp_ = initialHp_;
	homingAmmo_ = maxHomingAmmo_;
	homingRechargeTimer_ = 0.0f;

	// 生存フラグとディゾルブ設定の初期化
	isAlive_ = true;
	dissolveThreshold_ = 0.0f;
	useDissolve_ = false;

	// 武器モード・オートプレイ状態の初期化（初期は通常弾）
	isLockOnMode_ = false;
	wasWeaponModeChanged_ = false;
	moveInput_ = { 0.0f, 0.0f };
	autoMoveTime_ = 0.0f;
	autoWeaponSwitchTimer_ = 0.0f;
	autoHomingWaitTimer_ = 0.0f;

	// プールの初期化
	normalBulletPool_.Initialize(kMaxBullets);
	homingBulletPool_.Initialize(kMaxBullets);

	// 数式制御多面体ビジュアルの初期化
	InitializeGeometricVisual();
}

void Player::Update(const std::list<EnemyBase*>& enemies) {
	// 毎フレーム調整パラメータを同期（ImGui編集をリアルタイム反映）
	ApplyGlobalVariables();

	// ------------------------------------
	// 本体
	// ------------------------------------

	// プレイヤーの回転を常に(0, 0, 0)にする（親であるレールカメラの向きに平行にする）
	worldTransform_.rotation = { 0.0f, 0.0f, 0.0f };

	float dt = TimeManager::GetInstance()->GetDeltaTime();

	// 移動入力の更新（オートプレイ時は自動移動、通常時はキーボード入力）
	UpdateMoveInput(dt, enemies);

	// ステートの更新
	if (currentState_)
	{
		currentState_->Update(this);
	}

	// トランスフォーム行列の更新と転送
	worldTransform_.UpdateMatrix();

	// ------------------------------------
	// 幾何学多面体ビジュアルの更新
	// ------------------------------------
	UpdateGeometricVisual(dt);

	// ------------------------------------
	// スラスター・ダッシュ軌跡エフェクトの更新
	// ------------------------------------
	UpdateThrusterEffects(dt);

	// ------------------------------------
	// 空間浮遊塵（Space Dust）スピード演出の更新
	// ------------------------------------
	UpdateSpaceDust(dt);

	// ------------------------------------
	// 照準
	// ------------------------------------

	reticle_->Update(worldTransform_);


	wasWeaponModeChanged_ = false;

	// ------------------------------------
	// 弾
	// ------------------------------------
	
	// 攻撃
	Attack();
	
	// 弾の更新
	UpdateBullet(enemies);

	// 前フレームのワールド座標を保存
	prevWorldPos_ = worldTransform_.GetWorldPosition();
}

void Player::UpdateAnimationOnly() {
	// プレイヤーの回転を親のレールカメラに平行に保つ
	worldTransform_.rotation = { 0.0f, 0.0f, 0.0f };

	// トランスフォーム行列の更新と転送
	worldTransform_.UpdateMatrix();

	// 多面体ビジュアルの更新（回転アニメーション継続）
	float dt = TimeManager::GetInstance()->GetDeltaTime();
	UpdateGeometricVisual(dt);

	// 空間浮遊塵（Space Dust）の更新
	UpdateSpaceDust(dt);

	// 前フレームのワールド座標を保存
	prevWorldPos_ = worldTransform_.GetWorldPosition();
}

void Player::Draw() {
	// ------------------------------------
	// 本体（数式制御多面体ビジュアル）
	// ------------------------------------
	// 完全にディゾルブしきるまでは描画する（マテリアライズ未形成時は非表示）
	if ((isAlive_ || dissolveThreshold_ < 1.0f) && materializeProgress_ > 0.001f) {
		DrawGeometricVisual();
	}

	// ------------------------------------
	// 照準
	// ------------------------------------
	// 生存時、かつロックオンモードではなく、レティクル表示が許可され、マテリアライズ完了時のみ通常レティクルを描画
	if (isAlive_ && !isLockOnMode_ && isReticleVisible_ && materializeProgress_ >= 0.99f) {
		reticle_->Draw();
	}

	// ------------------------------------
	// 弾
	// ------------------------------------
	for (const auto& bullet : bullets_) {
		bullet->Draw();
	}
}

/// <summary>
/// ステートチェンジ
/// </summary>
/// <param name="newState"></param>
void Player::ChangeState(std::unique_ptr<IPlayerState> newState) {
	// 古い状態があれば Exit を呼ぶ
	if (currentState_)
	{
		currentState_->Exit(this);
	}

	// 新しいステートに所有権を移動
	currentState_ = std::move(newState);

	// 新しいステートを開始
	currentState_->Enter(this);
}

/// <summary>
/// 弾の更新
/// </summary>
void Player::UpdateBullet(const std::list<EnemyBase*>& enemies) {
	// クールダウンタイマーの更新
	if (cooldownTimer_ > 0.0f) {
		cooldownTimer_ -= TimeManager::GetInstance()->GetDeltaTime();
	}

	// ホーミング弾のリチャージタイマー更新（時間経過で1発ずつ復活）
	if (homingAmmo_ < maxHomingAmmo_) {
		homingRechargeTimer_ += TimeManager::GetInstance()->GetDeltaTime();
		if (homingRechargeTimer_ >= homingRechargeTime_) {
			homingAmmo_++;
			homingRechargeTimer_ -= homingRechargeTime_;
			if (homingAmmo_ >= maxHomingAmmo_) {
				homingRechargeTimer_ = 0.0f;
			}
		}
	} else if (homingAmmo_ > maxHomingAmmo_) {
		homingAmmo_ = maxHomingAmmo_;
	}

	// 弾の更新
	for (IPlayerBullet* bullet : bullets_) {
		bullet->Update(enemies);
	}

	bullets_.remove_if([this](IPlayerBullet* bullet) {
		if (bullet->IsDead()) {
			// 型を判定して適切なプールに返却
			if (auto* normal = dynamic_cast<NormalPlayerBullet*>(bullet)) {
				normalBulletPool_.Release(normal);
			} else if (auto* homing = dynamic_cast<HomingPlayerBullet*>(bullet)) {
				homingBulletPool_.Release(homing);
			}
			return true;
		}
		return false;
	});
}

bool Player::IsTargetedByActiveHomingBullet(const EnemyBase* enemy) const {
	if (!enemy) {
		return false;
	}
	for (const IPlayerBullet* bullet : bullets_) {
		if (bullet->IsDead()) {
			continue;
		}
		if (const auto* homing = dynamic_cast<const HomingPlayerBullet*>(bullet)) {
			if (homing->GetTarget() == enemy) {
				return true;
			}
		}
	}
	return false;
}

bool Player::IsAutoPlayEnabled() const {
	return GlobalVariables::GetInstance()->GetBoolValue("AutoPlay", "Enabled", true);
}

void Player::UpdateMoveInput(float deltaTime, const std::list<EnemyBase*>& enemies) {
	if (!isAlive_) {
		moveInput_ = { 0.0f, 0.0f };
		return;
	}

	if (!IsAutoPlayEnabled()) {
		auto* input = Input::GetInstance();
		Vector2 rawInput = { 0.0f, 0.0f };
		if (input->PushKey(DIK_D)) { rawInput.x += 1.0f; }
		if (input->PushKey(DIK_A)) { rawInput.x -= 1.0f; }
		if (input->PushKey(DIK_W)) { rawInput.y += 1.0f; }
		if (input->PushKey(DIK_S)) { rawInput.y -= 1.0f; }

		float len = std::sqrt(rawInput.x * rawInput.x + rawInput.y * rawInput.y);
		if (len > 0.0f) {
			rawInput.x /= len;
			rawInput.y /= len;
		}
		moveInput_ = rawInput;
		return;
	}

	// --- オートプレイ用 自動移動 ---
	autoMoveTime_ += deltaTime;

	GlobalVariables* gv = GlobalVariables::GetInstance();
	float moveLimitX = gv->GetFloatValue("Player", "MoveLimitX", 7.0f);
	float moveLimitY = gv->GetFloatValue("Player", "MoveLimitY", 3.5f);

	// 画面内を滑らかに巡回するリサージュ（8の字）ベース目標座標
	float targetX = std::sin(autoMoveTime_ * 0.95f) * moveLimitX * 0.72f
		+ std::sin(autoMoveTime_ * 2.10f) * moveLimitX * 0.14f;
	float targetY = std::sin(autoMoveTime_ * 1.45f) * moveLimitY * 0.65f
		+ std::cos(autoMoveTime_ * 0.65f) * moveLimitY * 0.15f;

	// 前方に生存している敵がいれば、照準が合いやすい方向へ緩やかに補正
	if (worldTransform_.parent && !enemies.empty()) {
		Matrix4x4 invParent = MakeInverseMatrix(worldTransform_.parent->matWorld);
		float bestDistZ = 140.0f;
		bool foundEnemy = false;
		Vector3 bestEnemyLocal = {};

		for (EnemyBase* enemy : enemies) {
			if (!enemy || !enemy->IsAlive()) {
				continue;
			}
			Vector3 enemyLocal = TransformCoord(enemy->GetWorldPosition(), invParent);
			float dz = enemyLocal.z - worldTransform_.translation.z;
			if (dz > 12.0f && dz < bestDistZ) {
				bestDistZ = dz;
				bestEnemyLocal = enemyLocal;
				foundEnemy = true;
			}
		}

		if (foundEnemy) {
			// Reticle::Update の倍率 (2.5f) に合わせて、敵方向へ寄せる目標座標を算出
			float aimX = std::clamp(bestEnemyLocal.x / 2.5f, -moveLimitX * 0.85f, moveLimitX * 0.85f);
			float aimY = std::clamp(bestEnemyLocal.y / 2.5f, -moveLimitY * 0.85f, moveLimitY * 0.85f);

			// 回避運動を残しつつ敵を狙うブレンド
			targetX = targetX * 0.45f + aimX * 0.55f;
			targetY = targetY * 0.45f + aimY * 0.55f;
		}
	}

	targetX = std::clamp(targetX, -moveLimitX * 0.90f, moveLimitX * 0.90f);
	targetY = std::clamp(targetY, -moveLimitY * 0.90f, moveLimitY * 0.90f);

	float dx = targetX - worldTransform_.translation.x;
	float dy = targetY - worldTransform_.translation.y;
	float dist = std::sqrt(dx * dx + dy * dy);

	if (dist > 0.05f) {
		float scale = (std::min)(1.0f, dist / 1.2f);
		moveInput_.x = (dx / dist) * scale;
		moveInput_.y = (dy / dist) * scale;
	} else {
		moveInput_ = { 0.0f, 0.0f };
	}
}

/// <summary>
/// 攻撃
/// </summary>
void Player::Attack() {
	if (!isAlive_) {
		return;
	}

	auto* input = Input::GetInstance();
	bool isShootInput = false;

	if (IsAutoPlayEnabled()) {
		float dt = TimeManager::GetInstance()->GetDeltaTime();
		float switchInterval = (std::max)(0.1f, GlobalVariables::GetInstance()->GetFloatValue("AutoPlay", "WeaponSwitchInterval", 3.0f));

		// 3秒ごとに通常弾 ⇔ ホーミング弾を切り替え
		autoWeaponSwitchTimer_ += dt;
		if (autoWeaponSwitchTimer_ >= switchInterval) {
			autoWeaponSwitchTimer_ -= switchInterval;
			isLockOnMode_ = !isLockOnMode_;
			wasWeaponModeChanged_ = true;
			autoHomingWaitTimer_ = 0.0f;
		}

		if (isLockOnMode_) {
			// ホーミング弾モード: ロックオン対象が溜まったら、または一定時間経過・切替直前で一斉発射
			if (homingAmmo_ > 0 && lockOn_ && !lockOn_->GetTargets().empty()) {
				autoHomingWaitTimer_ += dt;
				size_t targetCount = lockOn_->GetTargets().size();
				bool reachedFullLock = (targetCount >= static_cast<size_t>(homingAmmo_));
				bool waitedEnough = (autoHomingWaitTimer_ >= 0.45f);
				bool beforeSwitch = (autoWeaponSwitchTimer_ >= switchInterval - 0.15f);

				if (reachedFullLock || waitedEnough || beforeSwitch) {
					isShootInput = true;
					autoHomingWaitTimer_ = 0.0f;
				}
			} else {
				autoHomingWaitTimer_ = 0.0f;
			}
		} else {
			// 通常弾モード: クールダウンごとに連射
			isShootInput = true;
		}
	} else {
		if (input->TriggerKey(DIK_E)) {
			isLockOnMode_ = !isLockOnMode_; // 通常弾とホーミング弾を切り替え
			wasWeaponModeChanged_ = true;
		}

		// クールダウンが終了しており、キー入力があったら発射
		// ※ロックオンモード時は1回押すごとに一斉発射（TriggerKey）、通常モード時は長押し連射（PushKey）
		isShootInput = isLockOnMode_ ? input->TriggerKey(DIK_SPACE) : input->PushKey(DIK_SPACE);
	}

	if (isShootInput) {
		if(cooldownTimer_ <= 0.0f)
		{
			bool canShoot = false;
			NormalPlayerBullet* newBullet = nullptr;
			Vector3 spawnPos = worldTransform_.GetWorldPosition();
			Vector3 shootDir = {};

			if (isLockOnMode_) {
				// ロックオンモード時は、弾があり、かつロックオン対象が存在する場合のみ射撃可能
				if (homingAmmo_ > 0 && lockOn_ && !lockOn_->GetTargets().empty()) {
					const auto& targets = lockOn_->GetTargets();
					int shotCount = 0;
					std::unordered_set<const EnemyBase*> shotEnemies;

					for (EnemyBase* target : targets) {
						if (!target || !target->IsAlive()) {
							continue;
						}
						// 1体の敵に対して1発のみ発射（同一射撃内、および既に飛行中の弾がある敵はスキップ）
						if (shotEnemies.count(target) > 0 || IsTargetedByActiveHomingBullet(target)) {
							continue;
						}
						if (shotCount >= homingAmmo_) {
							break;
						}

						Vector3 targetPos = target->GetWorldPosition();

						// ターゲットへの方向ベクトル ＝ 終点(敵) － 始点(自機)
						Vector3 targetShootDir = targetPos - spawnPos;
						targetShootDir = Normalize(targetShootDir);

						// 自機の1フレームあたりの移動ベクトル（慣性）を計算
						Vector3 playerFrameVelocity = worldTransform_.GetWorldPosition() - prevWorldPos_;
						// 弾の速度（自機の速度＋射撃方向の弾速）
						Vector3 targetBulletVelocity = playerFrameVelocity + targetShootDir * bulletSpeed_;

						// ホーミング弾をプールから取得・初期化
						HomingPlayerBullet* homingBullet = homingBulletPool_.Acquire();
						if (homingBullet) {
							PlayerBulletParam param;
							param.camera = camera_;
							param.position = spawnPos;
							param.velocity = targetBulletVelocity;
							param.target = target;
							homingBullet->Initialize(param);
							bullets_.push_back(homingBullet);
							shotCount++;
							shotEnemies.insert(target);
						}
					}

					// 撃った分だけ残弾数を減らす
					homingAmmo_ -= shotCount;

					// 射撃した後は、ロックオンをクリアする
					lockOn_->ClearTargets();

					// クールダウンを設定（ホーミング弾の一斉射撃後は0.35秒のディレイ）
					cooldownTimer_ = 0.35f;
				}
			} else {
				// 通常モード時は常に射撃可能
				shootDir = reticle_->Get3DPosition() - spawnPos;
				shootDir = Normalize(shootDir);

				// 自機の1フレームあたりの移動ベクトル（慣性）を計算
				Vector3 playerFrameVelocity = worldTransform_.GetWorldPosition() - prevWorldPos_;
				// 弾の速度（自機の速度＋射撃方向の弾速）
				bulletVelocity_ = playerFrameVelocity + shootDir * bulletSpeed_;

				// 通常の弾をプールから取得・初期化
				newBullet = normalBulletPool_.Acquire();
				if (newBullet) {
					PlayerBulletParam param;
					param.camera = camera_;
					param.position = spawnPos;
					param.velocity = bulletVelocity_;
					newBullet->Initialize(param);
					canShoot = true;
				}
			}

			if (canShoot && newBullet) {
				// 弾を登録する
				bullets_.push_back(newBullet);

				// クールダウンを設定
				cooldownTimer_ = cooldownDuration_;
			}
		}
	}
}

void Player::OnCollision() {
	if (!isAlive_) {
		return;
	}

	// 被弾時にHPを減らす
	hp_ -= damagePerHit_;
	if (hp_ <= 0.0f) {
		hp_ = 0.0f;
		isAlive_ = false;
		ChangeState(std::make_unique<PlayerDeathState>());
	}
}

Vector3 Player::GetWorldPosition() {
	return worldTransform_.GetWorldPosition();
}

// ==============================================================================
// 数式制御多面体ビジュアル専用関数群
// ==============================================================================

/// <summary>
/// 幾何学多面体パーツの初期化
/// </summary>
void Player::InitializeGeometricVisual() {
	// ==========================================================================
	// コンパクトサイズ化（当たり判定半径0.5fに合わせた高密度クリスタル）
	// 背景の都市（シアン＆マゼンタ）と被らないよう、外殻を「ピュアホワイト」、
	// 中心核を「高輝度ゴールド」にし、内側からシアンとマゼンタが鮮烈に漏れる配色に再設計
	// ==========================================================================

	// 1. 外殻：正二十面体 (Icosahedron)
	// 半径 0.65f（背景の街からくっきりと浮き立つ純白の幾何ケージ＋半透明の黒面）
	outerShell_ = std::make_unique<WireframeObject>();
	outerShell_->Initialize();
	outerShell_->CreateIcosahedron(0.65f);
	outerShell_->SetCamera(camera_);
	outerShell_->SetColor({1.0f, 1.0f, 1.0f, 1.0f}); // まばゆいピュアホワイト
	outerShell_->SetFillEnabled(true);
	outerShell_->SetFillColor({0.0f, 0.0f, 0.0f, 0.55f}); // 背景を暗くしつつ内側が透ける半透明黒
	outerShell_->GetWorldTransform().parent = &worldTransform_;

	// 2. 中間層：正十二面体 (Dodecahedron)
	// 半径 0.42f（内側で回転するマゼンタの光フレーム＋不透明の黒面）
	middleShell_ = std::make_unique<WireframeObject>();
	middleShell_->Initialize();
	middleShell_->CreateDodecahedron(0.42f);
	middleShell_->SetCamera(camera_);
	middleShell_->SetColor({1.0f, 0.05f, 0.80f, 0.85f}); // ビビッドマゼンタ
	middleShell_->SetFillEnabled(true);
	middleShell_->SetFillColor({0.0f, 0.0f, 0.0f, 1.0f}); // 背景を遮蔽する不透明黒
	middleShell_->GetWorldTransform().parent = &worldTransform_;

	// 3. ジャイロリング (XY & XZ)
	// 半径 0.52f
	gyroRingX_ = std::make_unique<WireframeObject>();
	gyroRingX_->Initialize();
	gyroRingX_->CreateRing(0.52f, 32, 0); // XY
	gyroRingX_->SetCamera(camera_);
	gyroRingX_->SetColor({0.0f, 1.0f, 1.0f, 0.70f}); // シアンリング
	gyroRingX_->GetWorldTransform().parent = &worldTransform_;

	gyroRingY_ = std::make_unique<WireframeObject>();
	gyroRingY_->Initialize();
	gyroRingY_->CreateRing(0.52f, 32, 2); // XZ
	gyroRingY_->SetCamera(camera_);
	gyroRingY_->SetColor({1.0f, 0.85f, 0.25f, 0.65f}); // アクセントゴールドリング
	gyroRingY_->GetWorldTransform().parent = &worldTransform_;

	// 4. 内側中心核 (Center Core: 当たり判定ビーコン)
	// 正八面体 半径 0.15f
	// 背景のシアン/マゼンタの街に絶対にない「エレクトリック・ゴールド」で自機中心を明示！
	centerCore_ = std::make_unique<WireframeObject>();
	centerCore_->Initialize();
	centerCore_->CreateOctahedron(0.15f);
	centerCore_->SetCamera(camera_);
	centerCore_->SetColor({1.0f, 0.92f, 0.20f, 1.0f}); // 超高輝度ゴールド（当たり判定中心）
	centerCore_->SetFillEnabled(true);
	centerCore_->SetFillColor({0.0f, 0.0f, 0.0f, 1.0f});
	centerCore_->GetWorldTransform().parent = &worldTransform_;

	// 5. 内側偏心公転光核：シアン光 (Cyan Core)
	// 正八面体 半径 0.08f
	cyanCore_ = std::make_unique<WireframeObject>();
	cyanCore_->Initialize();
	cyanCore_->CreateOctahedron(0.08f);
	cyanCore_->SetCamera(camera_);
	cyanCore_->SetColor({0.0f, 1.0f, 1.0f, 1.0f}); // 高彩度シアン
	cyanCore_->SetFillEnabled(true);
	cyanCore_->SetFillColor({0.0f, 0.0f, 0.0f, 1.0f});
	cyanCore_->GetWorldTransform().parent = &worldTransform_;

	// 6. 内側偏心公転光核：マゼンタ光 (Magenta Core)
	// 正八面体 半径 0.08f
	magentaCore_ = std::make_unique<WireframeObject>();
	magentaCore_->Initialize();
	magentaCore_->CreateOctahedron(0.08f);
	magentaCore_->SetCamera(camera_);
	magentaCore_->SetColor({1.0f, 0.0f, 0.85f, 1.0f}); // 高彩度マゼンタ
	magentaCore_->SetFillEnabled(true);
	magentaCore_->SetFillColor({0.0f, 0.0f, 0.0f, 1.0f});
	magentaCore_->GetWorldTransform().parent = &worldTransform_;

	// 7. 前方幾何学ポインター (Forward Vector Pointer)
	// 進行方向（Z+）を指すゴールドクリスタル
	forwardPointer_ = std::make_unique<WireframeObject>();
	forwardPointer_->Initialize();
	forwardPointer_->CreateOctahedron(0.10f);
	forwardPointer_->SetCamera(camera_);
	forwardPointer_->SetColor({1.0f, 0.90f, 0.30f, 0.95f}); // ゴールドポインター
	forwardPointer_->SetFillEnabled(true);
	forwardPointer_->SetFillColor({0.0f, 0.0f, 0.0f, 1.0f});
	forwardPointer_->GetWorldTransform().parent = &worldTransform_;
	forwardPointer_->GetWorldTransform().scale = {0.18f, 0.18f, 0.70f};
	forwardPointer_->GetWorldTransform().translation = {0.0f, 0.0f, 0.55f};

	visualTime_ = 0.0f;
	currentTilt_ = {0.0f, 0.0f, 0.0f};
	targetTilt_ = {0.0f, 0.0f, 0.0f};
}

/// <summary>
/// 幾何学多面体パーツのアニメーション・数式制御
/// </summary>
void Player::UpdateGeometricVisual(float deltaTime) {
	visualTime_ += deltaTime;

	// ----------------------------------------------------
	// 1. 移動入力に応じたリアクティブ・バンク / ティルト
	// ----------------------------------------------------
	float inputX = moveInput_.x;
	float inputY = moveInput_.y;

	// 目標ティルト角（左右バンクロールZ、上下ピッチX）
	targetTilt_.z = -inputX * 0.30f;
	targetTilt_.x = -inputY * 0.18f;

	// スムーズな補間 (Lerp)
	const float tiltLerpSpeed = 10.0f;
	currentTilt_.x += (targetTilt_.x - currentTilt_.x) * (std::min)(1.0f, tiltLerpSpeed * deltaTime);
	currentTilt_.y += (targetTilt_.y - currentTilt_.y) * (std::min)(1.0f, tiltLerpSpeed * deltaTime);
	currentTilt_.z += (targetTilt_.z - currentTilt_.z) * (std::min)(1.0f, tiltLerpSpeed * deltaTime);

	// ----------------------------------------------------
	// 2. 数式制御の非同期回転（マテリアライズ高速スピンアップ対応）
	// ----------------------------------------------------
	float spinBoost = 1.0f;
	if (materializeProgress_ < 1.0f && materializeProgress_ > 0.0f) {
		spinBoost = 1.0f + (1.0f - materializeProgress_) * 7.5f; // 最大8.5倍の超高速スピン
	}

	// 外殻二十面体：ゆったりとした2軸回転
	outerRotation_.y += 0.35f * spinBoost * deltaTime;
	outerRotation_.x += 0.22f * spinBoost * deltaTime;

	// 中間十二面体：外殻とは逆回転＋別軸の角速度
	middleRotation_.y -= 0.50f * spinBoost * deltaTime;
	middleRotation_.z += 0.32f * spinBoost * deltaTime;
	middleRotation_.x -= 0.15f * spinBoost * deltaTime;

	// ジャイロリング：軌道回転
	gyroRotationX_.z += 0.75f * spinBoost * deltaTime;
	gyroRotationX_.x += 0.30f * spinBoost * deltaTime;
	gyroRotationY_.y -= 0.65f * spinBoost * deltaTime;
	gyroRotationY_.z -= 0.25f * spinBoost * deltaTime;

	// 中心核：微細なスピン
	centerCoreRotation_.y += 0.90f * spinBoost * deltaTime;
	centerCoreRotation_.x += 0.45f * spinBoost * deltaTime;

	// ----------------------------------------------------
	// 3. 幾何学的呼吸パルス（Mathematical Breathing Pulse）
	// ----------------------------------------------------
	float pulseOuter = 1.0f + 0.035f * std::sin(visualTime_ * 1.8f);
	float pulseMiddle = 1.0f + 0.050f * std::sin(visualTime_ * 2.5f + 1.57f);
	float pulseCore = 1.0f + 0.080f * std::sin(visualTime_ * 4.0f);

	// ----------------------------------------------------
	// 4. 内側光核の公転（Cyan & Magenta Twin Cores）
	// ----------------------------------------------------
	// 死亡ディゾルブ進行によるパーツごとの段階的残存度 (1.0 -> 0.0)
	float outerHealth = 1.0f;
	float midHealth   = 1.0f;
	float coreHealth  = 1.0f;
	if (useDissolve_ || dissolveThreshold_ > 0.0f) {
		// 外殻：0.0f 〜 0.35f で崩壊・剥落
		outerHealth = (std::clamp)(1.0f - (dissolveThreshold_ - 0.00f) / 0.35f, 0.0f, 1.0f);
		// 中間層：0.30f 〜 0.68f で軸ブレ・爆散
		midHealth   = (std::clamp)(1.0f - (dissolveThreshold_ - 0.30f) / 0.38f, 0.0f, 1.0f);
		// 中心核：0.65f 〜 1.00f で公転拡散・臨界崩壊
		coreHealth  = (std::clamp)(1.0f - (dissolveThreshold_ - 0.65f) / 0.35f, 0.0f, 1.0f);
	}

	// コア崩壊時は公転半径が遠心力で外側へ螺旋拡散
	float orbitRadius = 0.20f;
	float orbitSpeed = 2.4f;
	if (midHealth < 1.0f) {
		orbitSpeed = 6.0f; // 中間層が壊れると高速化
	}
	if (coreHealth < 1.0f) {
		orbitRadius += (1.0f - coreHealth) * 1.6f; // 遠心力で外側へ大きく螺旋拡散
		orbitSpeed = 14.0f + (1.0f - coreHealth) * 12.0f; // 猛スピードで螺旋拡散
	}
	float orbitAngle = visualTime_ * orbitSpeed;

	Vector3 cyanPos = {
		std::cos(orbitAngle) * orbitRadius,
		std::sin(orbitAngle * 2.0f) * (0.08f + (1.0f - coreHealth) * 0.5f),
		std::sin(orbitAngle) * orbitRadius
	};
	Vector3 magentaPos = {
		-cyanPos.x,
		-cyanPos.y,
		-cyanPos.z
	};

	// ----------------------------------------------------
	// 5. 各パーツのトランスフォーム設定・更新 (ライン単位の漸進的形成・崩壊 drawRatio_ 対応)
	// ----------------------------------------------------
	float coreProg = (std::clamp)((materializeProgress_ - 0.0f) / 0.40f, 0.0f, 1.0f);
	float midProg  = (std::clamp)((materializeProgress_ - 0.20f) / 0.50f, 0.0f, 1.0f);
	float outerProg= (std::clamp)((materializeProgress_ - 0.45f) / 0.55f, 0.0f, 1.0f);

	auto MaterializeScale = [](float prog) {
		if (prog <= 0.0f) return 0.0f;
		if (prog >= 1.0f) return 1.0f;
		return 0.82f + 0.18f * (prog * prog * (3.0f - 2.0f * prog));
	};
	float scaleCoreMult = (coreProg >= 1.0f) ? 1.0f : MaterializeScale(coreProg);
	float scaleMidMult  = (midProg >= 1.0f)  ? 1.0f : MaterializeScale(midProg);
	float scaleOuterMult= (outerProg >= 1.0f)? 1.0f : MaterializeScale(outerProg);

	// 外殻二十面体（0.0〜0.35で線が欠落しながら外側へ急拡大・弾け飛び）
	const float outerRatio = outerProg * outerHealth;
	const float midRatio = midProg * midHealth;
	const float coreRatio = coreProg * coreHealth;

	if (outerShell_) {
		auto& tf = outerShell_->GetWorldTransform();
		// 崩壊が進むにつれて回転が急加速
		float spinAccel = (outerHealth < 1.0f) ? (1.0f - outerHealth) * 5.0f : 0.0f;
		tf.rotation = {
			outerRotation_.x + currentTilt_.x + spinAccel * 0.7f,
			outerRotation_.y + currentTilt_.y + spinAccel,
			outerRotation_.z + currentTilt_.z + spinAccel * 0.5f
		};
		// 外側へ破断拡大 (1.0 -> 2.4倍)
		float breakScale = (outerHealth < 1.0f) ? (1.0f + std::pow(1.0f - outerHealth, 1.2f) * 1.5f) : 1.0f;
		float s = pulseOuter * scaleOuterMult * breakScale;
		tf.scale = {s, s, s};
		// 破片が前方へ少し吹き飛ぶ
		tf.translation = { 0.0f, 0.0f, (outerHealth < 1.0f) ? (1.0f - outerHealth) * 0.5f : 0.0f };
		outerShell_->SetDrawRatio(outerRatio);
		outerShell_->SetFillEnabled(outerRatio >= 0.75f);
		outerShell_->SetFillColor({ 0.0f, 0.0f, 0.0f, 0.55f * outerRatio });
		outerShell_->Update();
	}

	// 中間十二面体（0.30〜0.68で線が欠落しながら爆散）
	if (middleShell_) {
		auto& tf = middleShell_->GetWorldTransform();
		float spinAccel = (midHealth < 1.0f) ? (1.0f - midHealth) * 6.5f : 0.0f;
		tf.rotation = {
			middleRotation_.x + currentTilt_.x - spinAccel * 0.4f,
			middleRotation_.y + currentTilt_.y - spinAccel,
			middleRotation_.z + currentTilt_.z + spinAccel * 0.8f
		};
		float breakScale = (midHealth < 1.0f) ? (1.0f + std::pow(1.0f - midHealth, 1.2f) * 1.8f) : 1.0f;
		float s = pulseMiddle * scaleMidMult * breakScale;
		tf.scale = {s, s, s};
		middleShell_->SetDrawRatio(midRatio);
		middleShell_->SetFillEnabled(midRatio >= 0.75f);
		middleShell_->Update();
	}

	// ジャイロリング（過負荷で不均等に歪みながら爆散）
	if (gyroRingX_) {
		auto& tf = gyroRingX_->GetWorldTransform();
		float spinAccel = (midHealth < 1.0f) ? (1.0f - midHealth) * 8.0f : 0.0f;
		tf.rotation = {
			gyroRotationX_.x + currentTilt_.x + spinAccel * 0.5f,
			gyroRotationX_.y + currentTilt_.y,
			gyroRotationX_.z + currentTilt_.z + spinAccel
		};
		float breakX = (midHealth < 1.0f) ? (1.0f + (1.0f - midHealth) * 2.2f) : 1.0f;
		float breakY = (midHealth < 1.0f) ? (1.0f + (1.0f - midHealth) * 1.2f) : 1.0f;
		tf.scale = {scaleMidMult * breakX, scaleMidMult * breakY, scaleMidMult * breakX};
		gyroRingX_->SetDrawRatio(midProg * midHealth);
		gyroRingX_->Update();
	}

	if (gyroRingY_) {
		auto& tf = gyroRingY_->GetWorldTransform();
		float spinAccel = (midHealth < 1.0f) ? (1.0f - midHealth) * 8.0f : 0.0f;
		tf.rotation = {
			gyroRotationY_.x + currentTilt_.x,
			gyroRotationY_.y + currentTilt_.y - spinAccel,
			gyroRotationY_.z + currentTilt_.z - spinAccel * 0.5f
		};
		float breakX = (midHealth < 1.0f) ? (1.0f + (1.0f - midHealth) * 1.3f) : 1.0f;
		float breakZ = (midHealth < 1.0f) ? (1.0f + (1.0f - midHealth) * 2.4f) : 1.0f;
		tf.scale = {scaleMidMult * breakX, scaleMidMult * breakX, scaleMidMult * breakZ};
		gyroRingY_->SetDrawRatio(midProg * midHealth);
		gyroRingY_->Update();
	}

	// 中心核（臨界膨張・超爆散）
	if (centerCore_) {
		auto& tf = centerCore_->GetWorldTransform();
		float spinAccel = (coreHealth < 1.0f) ? (1.0f - coreHealth) * 12.0f : 0.0f;
		tf.rotation = {
			centerCoreRotation_.x + currentTilt_.x + spinAccel * 0.6f,
			centerCoreRotation_.y + currentTilt_.y + spinAccel,
			centerCoreRotation_.z + currentTilt_.z
		};
		// 臨界爆散直前に一気に巨大化して弾け飛ぶ (1.0 -> 3.2倍)
		float explodeScale = (coreHealth < 1.0f)
			? (1.0f + std::pow(1.0f - coreHealth, 1.5f) * 2.4f)
			: 1.0f;
		float s = pulseCore * scaleCoreMult * explodeScale;
		tf.scale = {s, s, s};
		centerCore_->SetDrawRatio(coreRatio);
		centerCore_->SetFillEnabled(coreRatio >= 0.72f);
		centerCore_->Update();
	}

	// シアン光核
	if (cyanCore_) {
		auto& tf = cyanCore_->GetWorldTransform();
		tf.translation = cyanPos * scaleCoreMult;
		tf.rotation = {centerCoreRotation_.y * 2.5f, centerCoreRotation_.x * 2.5f, 0.0f};
		float coreScale = (coreHealth < 1.0f) ? (coreHealth * (1.0f + (1.0f - coreHealth) * 1.5f)) : 1.0f;
		tf.scale = {scaleCoreMult * coreScale, scaleCoreMult * coreScale, scaleCoreMult * coreScale};
		cyanCore_->SetDrawRatio(coreRatio);
		cyanCore_->SetFillEnabled(coreRatio >= 0.72f);
		cyanCore_->Update();
	}

	// マゼンタ光核
	if (magentaCore_) {
		auto& tf = magentaCore_->GetWorldTransform();
		tf.translation = magentaPos * scaleCoreMult;
		tf.rotation = {-centerCoreRotation_.y * 2.5f, -centerCoreRotation_.x * 2.5f, 0.0f};
		float coreScale = (coreHealth < 1.0f) ? (coreHealth * (1.0f + (1.0f - coreHealth) * 1.5f)) : 1.0f;
		tf.scale = {scaleCoreMult * coreScale, scaleCoreMult * coreScale, scaleCoreMult * coreScale};
		magentaCore_->SetDrawRatio(coreRatio);
		magentaCore_->SetFillEnabled(coreRatio >= 0.72f);
		magentaCore_->Update();
	}

	// 前方ポインター（外殻と同時に破損）
	if (forwardPointer_) {
		auto& tf = forwardPointer_->GetWorldTransform();
		tf.rotation = currentTilt_;
		float breakZ = (outerHealth < 1.0f) ? (1.0f + (1.0f - outerHealth) * 1.5f) : 1.0f;
		tf.scale = {scaleOuterMult, scaleOuterMult, scaleOuterMult * breakZ};
		tf.translation = {0.0f, 0.0f, 0.55f + (1.0f - outerHealth) * 0.8f};
		forwardPointer_->SetDrawRatio(outerRatio);
		forwardPointer_->SetFillEnabled(outerRatio >= 0.75f);
		forwardPointer_->Update();
	}

	// ----------------------------------------------------
	// 6. カラー・ショート明滅制御
	// ----------------------------------------------------
	// 形成中の明滅
	float matGlow = 1.0f;
	if (materializeProgress_ < 1.0f && materializeProgress_ > 0.0f) {
		matGlow = 1.0f + 0.5f * std::sin(visualTime_ * 32.0f);
	}

	// 外殻：破損中は激しいショートスパーク（白と赤の超高速点滅）
	if (outerShell_) {
		float shimmer = (0.90f + 0.10f * std::sin(visualTime_ * 3.0f)) * matGlow;
		Vector4 c;
		if (outerHealth < 1.0f) {
			float strobe = (std::sin(visualTime_ * 48.0f) > 0.0f) ? 1.0f : 0.2f;
			c = Vector4{ 1.0f, 0.2f * outerHealth + 0.8f * strobe, 0.2f * outerHealth + 0.8f * strobe, outerProg * outerHealth };
		} else {
			c = Vector4{ 1.0f * shimmer, 1.0f * shimmer, 1.0f * shimmer, outerProg };
		}
		outerShell_->SetColor(c);
	}
	// 中間層：破損中はマゼンタ過負荷・プラズマストロボ
	if (middleShell_) {
		float shimmer = (0.85f + 0.15f * std::cos(visualTime_ * 3.0f)) * matGlow;
		Vector4 c;
		if (midHealth < 1.0f) {
			float strobe = (std::sin(visualTime_ * 42.0f) > 0.0f) ? 1.0f : 0.1f;
			c = Vector4{ 1.0f, 0.1f * midHealth + 0.9f * strobe, 0.7f * midHealth, 0.90f * midProg * midHealth };
		} else {
			c = Vector4{ 1.0f * shimmer, 0.05f * shimmer, 0.80f * shimmer, 0.85f * midProg };
		}
		middleShell_->SetColor(c);
	}
	if (gyroRingX_) {
		float strobe = (midHealth < 1.0f && std::sin(visualTime_ * 36.0f) > 0.0f) ? 1.5f : 1.0f;
		gyroRingX_->SetColor({0.3f * matGlow * strobe, 0.9f * matGlow * strobe, 1.0f * matGlow * strobe, 0.85f * midProg * midHealth});
	}
	if (gyroRingY_) {
		float strobe = (midHealth < 1.0f && std::sin(visualTime_ * 36.0f) < 0.0f) ? 1.5f : 1.0f;
		gyroRingY_->SetColor({1.0f * matGlow * strobe, 0.3f * matGlow * strobe, 0.9f * matGlow * strobe, 0.85f * midProg * midHealth});
	}
	// 中心核：臨界時は超高輝度プラズマゴールド＆ホワイトの限界ストロボ発光
	if (centerCore_) {
		if (coreHealth < 1.0f) {
			float strobe = (std::sin(visualTime_ * 55.0f) > 0.0f) ? 2.0f : 0.4f;
			centerCore_->SetColor({1.0f * strobe, 0.95f * strobe, 0.4f * strobe, coreProg * coreHealth});
		} else {
			float pulse = (0.85f + 0.15f * std::sin(visualTime_ * 5.0f)) * matGlow;
			centerCore_->SetColor({1.0f * pulse, 0.92f * pulse, 0.20f * pulse, coreProg * coreHealth});
		}
	}
	// シアン光核
	if (cyanCore_) {
		cyanCore_->SetColor({0.0f, 1.0f * matGlow, 1.0f * matGlow, coreProg * coreHealth});
	}
	// マゼンタ光核
	if (magentaCore_) {
		magentaCore_->SetColor({1.0f * matGlow, 0.0f, 0.85f * matGlow, coreProg * coreHealth});
	}
	// 前方ポインター
	if (forwardPointer_) {
		forwardPointer_->SetColor({1.0f * matGlow, 0.90f * matGlow, 0.30f * matGlow, 0.95f * outerProg * outerHealth});
	}
}

/// <summary>
/// 幾何学多面体パーツの描画（段階的崩壊に対応）
/// </summary>
void Player::DrawGeometricVisual() {
	if (materializeProgress_ <= 0.001f) return;

	float coreProg = (std::clamp)((materializeProgress_ - 0.0f) / 0.40f, 0.0f, 1.0f);
	float midProg  = (std::clamp)((materializeProgress_ - 0.25f) / 0.45f, 0.0f, 1.0f);
	float outerProg= (std::clamp)((materializeProgress_ - 0.50f) / 0.50f, 0.0f, 1.0f);

	// 破壊・ディゾルブによる段階別ヘルス (1.0 -> 0.0)
	float outerHealth = 1.0f;
	float midHealth   = 1.0f;
	float coreHealth  = 1.0f;
	if (useDissolve_ || dissolveThreshold_ > 0.0f) {
		outerHealth = (std::clamp)(1.0f - (dissolveThreshold_ - 0.00f) / 0.35f, 0.0f, 1.0f);
		midHealth   = (std::clamp)(1.0f - (dissolveThreshold_ - 0.30f) / 0.38f, 0.0f, 1.0f);
		coreHealth  = (std::clamp)(1.0f - (dissolveThreshold_ - 0.65f) / 0.35f, 0.0f, 1.0f);
	}

	// 1. 内側コア（シアン＆マゼンタ＆中心ビーコン）: 0.65〜1.00まで残存
	if (coreProg > 0.001f && coreHealth > 0.001f) {
		if (cyanCore_) cyanCore_->Draw();
		if (magentaCore_) magentaCore_->Draw();
		if (centerCore_) centerCore_->Draw();
	}

	// 2. 中間層（十二面体マゼンタ＆ジャイロリング）: 0.0〜0.68まで残存
	if (midProg > 0.001f && midHealth > 0.001f) {
		if (middleShell_) middleShell_->Draw();
		if (gyroRingX_) gyroRingX_->Draw();
		if (gyroRingY_) gyroRingY_->Draw();
	}

	// 3. 前方ポインター（不透明黒面）→ 外殻（半透明黒面）の順で描画
	if (outerProg > 0.001f && outerHealth > 0.001f) {
		if (forwardPointer_) forwardPointer_->Draw();
		if (outerShell_) outerShell_->Draw();
	}
}

/// <summary>
/// スラスター噴射＆ダッシュ・クイック移動時の軌跡エフェクト
/// </summary>
void Player::UpdateThrusterEffects(float deltaTime) {
	if (!isAlive_ || materializeProgress_ < 0.95f) {
		return;
	}

	Vector3 currentInput = { moveInput_.x, moveInput_.y, 0.0f };

	float currentInputLen = std::sqrt(currentInput.x * currentInput.x + currentInput.y * currentInput.y);

	// 急加速・切り返し判定（停止状態からの移動開始、または進行方向の急変）
	bool triggerDash = false;
	if (currentInputLen > 0.1f) {
		if (moveInputLength_ <= 0.1f) {
			triggerDash = true; // 停止からの踏み込み
		} else {
			// 方向の反転・急激な切り返し（内積が小さい、またはマイナス）
			float dot = (currentInput.x * lastMoveInput_.x + currentInput.y * lastMoveInput_.y) / (currentInputLen * moveInputLength_);
			if (dot < 0.2f) {
				triggerDash = true;
			}
		}
	}

	if (triggerDash) {
		isDashing_ = true;
		dashTimer_ = 0.22f; // ダッシュバースト持続時間
	}

	if (dashTimer_ > 0.0f) {
		dashTimer_ -= deltaTime;
		if (dashTimer_ <= 0.0f) {
			isDashing_ = false;
		}
	}

	Vector3 playerPos = worldTransform_.GetWorldPosition();

	// 1. 常時スラスター噴射（ネオンシアン & マゼンタの二重螺旋スラスター）
	// 自機の中心核で公転している Cyan/Magenta ツインコアのエネルギーが後方へ渦巻いて放出されるイメージ
	thrusterTimer_ += deltaTime;
	// 螺旋の滑らかな軌跡を描くため、高頻度(約0.016秒=毎フレーム)で螺旋上の位置を計算して配置
	const float thrusterInterval = (currentInputLen > 0.1f) ? 0.014f : 0.020f;

	auto* particleMgr = ParticleManager::GetInstance();
	while (thrusterTimer_ >= thrusterInterval) {
		thrusterTimer_ -= thrusterInterval;

		// 螺旋の回転角（visualTime_ をベースに高速回転）
		// 移動中は回転速度が加速し、より引き締まった高速スクリューになる
		const float helixRotSpeed = (currentInputLen > 0.1f) ? 22.0f : 15.0f;
		float helixAngle = visualTime_ * helixRotSpeed;

		// 螺旋の半径（機体中央後方から細身のビームのように絡み合う）
		const float helixRadius = (currentInputLen > 0.1f) ? 0.22f : 0.16f;

		// 後方への推進初速
		float fwdThrust = (currentInputLen > 0.1f) ? -13.0f : -9.0f;

		// 移動入力の逆方向へのわずかな慣性
		Vector3 baseMoveVel = {
			-currentInput.x * 1.8f,
			-currentInput.y * 1.8f,
			fwdThrust
		};

		// 2つの螺旋鎖（ストランド0: シアン、ストランド1: マゼンタ は180度反転）
		for (int strand = 0; strand < 2; ++strand) {
			float strandAngle = helixAngle + (strand == 0 ? 0.0f : 3.14159265f);

			// 螺旋円周上のオフセット座標 (XY平面上の円運動)
			float cosA = std::cos(strandAngle);
			float sinA = std::sin(strandAngle);

			// 発生位置: 機体後方（Z = -0.75m）の螺旋円周上
			Vector3 helixPos = playerPos + Vector3{
				cosA * helixRadius,
				sinA * helixRadius,
				-0.75f
			};

			// 接線方向の回転速度ベクトル（渦巻くような速度成分）
			// 半径方向の外向き速度はゼロにし、綺麗に螺旋を描きながら後方へ吹き飛ぶ
			const float swirlSpeed = 2.5f;
			Vector3 swirlVel = {
				-sinA * swirlSpeed,
				 cosA * swirlSpeed,
				 0.0f
			};

			Vector3 finalVel = baseMoveVel + swirlVel;

			// カラー（ストランド0: 鮮烈なネオンシアン, ストランド1: 鮮烈なネオンマゼンタ）
			Vector4 helixColor = (strand == 0)
				? Vector4{ 0.05f, 0.95f, 1.0f, 0.85f }   // シアン
				: Vector4{ 1.00f, 0.15f, 0.85f, 0.85f }; // マゼンタ

			// 寿命を0.10秒前後に抑えて後方へ飛び去るため、視界を塞がずくっきりと二重螺旋が見える
			float pScale = (currentInputLen > 0.1f) ? 0.17f : 0.13f;
			particleMgr->Emit("CircleParticle", helixPos, finalVel, helixColor, { pScale, pScale, pScale }, 0.11f, 1);
		}
	}

	// 2. ダッシュ／クイック回避時のバースト軌跡（DigitalGlitchBox）
	// 移動開始時や切り返し時のみ、自機の後方に小さく綺麗なデジタルボクセルがシュッと流れる
	if (isDashing_) {
		Vector3 dashEmitPos = playerPos + Vector3{
			Random::RangeFloat(-0.25f, 0.25f),
			Random::RangeFloat(-0.25f, 0.25f),
			-0.85f
		};

		Vector3 dashBoxVel = {
			-currentInput.x * 3.5f + Random::RangeFloat(-0.5f, 0.5f),
			-currentInput.y * 3.5f + Random::RangeFloat(-0.5f, 0.5f),
			-14.0f
		};

		static const std::array<Vector4, 3> kDashColors = {
			Vector4{ 0.2f, 1.0f, 1.0f, 0.85f },  // シアン
			Vector4{ 1.0f, 0.3f, 0.9f, 0.85f },  // マゼンタ
			Vector4{ 1.0f, 0.95f, 0.4f, 0.85f }  // ゴールド
		};
		Vector4 boxCol = kDashColors[Random::RangeInt(0, static_cast<int>(kDashColors.size()) - 1)];
		float boxScale = Random::RangeFloat(0.12f, 0.18f);
		// 短寿命(0.12秒)で後方へ高速で飛び去るため、視界を邪魔しない
		particleMgr->Emit("DigitalGlitchBox", dashEmitPos, dashBoxVel, boxCol, { boxScale, boxScale, boxScale }, 0.12f, 1);
	}

	lastMoveInput_ = currentInput;
	moveInputLength_ = currentInputLen;
}

/// <summary>
/// 空間浮遊塵（Space Dust）／スピードライン演出
/// 自機の前方に粒子を散布し、猛スピードで後方（すれ違う位置）へ流す
/// </summary>
void Player::UpdateSpaceDust(float deltaTime) {
	if (!isAlive_ || materializeProgress_ < 0.95f || !camera_) {
		return;
	}

	spaceDustTimer_ += deltaTime;

	// 生成インターバル（通常時 0.016秒 ≒ 毎フレーム1個、高速移動/ダッシュ時は2倍の頻度）
	const float spawnInterval = isDashing_ ? 0.008f : (moveInputLength_ > 0.1f ? 0.012f : 0.016f);

	auto* particleMgr = ParticleManager::GetInstance();

	// カメラのワールド姿勢行列から基底ベクトル（ワールド方向）を取得
	// 行列の行0: Right, 行1: Up, 行2: Forward
	Vector3 forward = { camera_->matWorld.m[2][0], camera_->matWorld.m[2][1], camera_->matWorld.m[2][2] };
	Vector3 right   = { camera_->matWorld.m[0][0], camera_->matWorld.m[0][1], camera_->matWorld.m[0][2] };
	Vector3 up      = { camera_->matWorld.m[1][0], camera_->matWorld.m[1][1], camera_->matWorld.m[1][2] };
	forward = Normalize(forward);
	right   = Normalize(right);
	up      = Normalize(up);

	Vector3 playerPos = worldTransform_.GetWorldPosition();

	while (spaceDustTimer_ >= spawnInterval) {
		spaceDustTimer_ -= spawnInterval;

		// 1. スポーン位置：自機・カメラの前方空間（距離 35m 〜 70m）
		float spawnDist = Random::RangeFloat(35.0f, 70.0f);

		// 画面の視界（錐台）に合わせて左右・上下に散布（距離が遠いほど広く分布）
		float spreadScale = spawnDist * 0.32f;
		float offsetX = Random::RangeFloat(-spreadScale * 1.5f, spreadScale * 1.5f);
		float offsetY = Random::RangeFloat(-spreadScale * 0.9f, spreadScale * 0.9f);

		// 自機の直前中央（照準・レティクルエリア）は適度に空けて視認性を確保（トンネル効果）
		if (std::abs(offsetX) < 1.8f && std::abs(offsetY) < 1.4f) {
			offsetX += (offsetX >= 0.0f ? 2.5f : -2.5f);
		}

		Vector3 spawnPos = playerPos + forward * spawnDist + right * offsetX + up * offsetY;

		// 2. 速度設定：後方へ猛スピードで流す
		float baseSpeed = isDashing_ ? 130.0f : (moveInputLength_ > 0.1f ? 95.0f : 80.0f);
		float dustSpeed = baseSpeed + Random::RangeFloat(-10.0f, 15.0f);

		Vector3 dustVel = forward * (-dustSpeed);

		// 自機の移動入力に応じた視差・慣性（自機が右に動けば塵は左にわずかに流れる）
		if (moveInputLength_ > 0.1f) {
			dustVel -= right * (lastMoveInput_.x * 4.5f);
			dustVel -= up * (lastMoveInput_.y * 4.5f);
		}

		// 3. 寿命：自機とカメラを通り抜けて背後に消えるまでの時間
		float lifeTime = (spawnDist + 20.0f) / dustSpeed;

		// 4. パーティクルのバリエーション
		// 80%：微小な星屑（淡いシアン〜ホワイト）
		// 15%：スピード粒子（輝度の高い純白光）
		// 5%：サイバー空間の微小グリッチボクセル
		float typeRoll = Random::RangeFloat(0.0f, 1.0f);
		if (typeRoll < 0.80f) {
			Vector4 color = { 0.60f, 0.90f, 1.0f, Random::RangeFloat(0.40f, 0.70f) };
			float pScale = Random::RangeFloat(0.04f, 0.07f);
			particleMgr->Emit("CircleParticle", spawnPos, dustVel, color, { pScale, pScale, pScale }, lifeTime, 1);
		} else if (typeRoll < 0.95f) {
			Vector4 color = { 0.95f, 0.98f, 1.0f, Random::RangeFloat(0.70f, 0.95f) };
			float pScale = Random::RangeFloat(0.08f, 0.12f);
			particleMgr->Emit("CircleParticle", spawnPos, dustVel, color, { pScale, pScale, pScale }, lifeTime, 1);
		} else {
			Vector4 color = { 0.30f, 1.0f, 1.0f, 0.75f };
			float pScale = Random::RangeFloat(0.06f, 0.09f);
			particleMgr->Emit("DigitalGlitchBox", spawnPos, dustVel, color, { pScale, pScale, pScale }, lifeTime, 1);
		}
	}
}

void Player::RegisterGlobalVariables() {
	GlobalVariables* gv = GlobalVariables::GetInstance();
	const char* group = "Player";
	gv->CreateGroup(group);
	gv->AddItem(group, "InitialHP", 100.0f);
	gv->AddItem(group, "DamagePerHit", 100.0f);
	gv->AddItem(group, "MoveSpeed", 0.2f);
	gv->AddItem(group, "MoveLimitX", 7.0f);
	gv->AddItem(group, "MoveLimitY", 3.5f);
	gv->AddItem(group, "CollisionRadius", 0.5f);
	gv->AddItem(group, "BulletSpeed", 7.0f);
	gv->AddItem(group, "CooldownDuration", 0.1f);
	gv->AddItem(group, "MaxHomingAmmo", 5);
	gv->AddItem(group, "HomingRechargeTime", 2.0f);
	gv->AddItem(group, "HomingCollisionRadius", 0.8f);
	gv->AddItem(group, "HomingReflectDuration", 0.45f);
	gv->AddItem(group, "DissolveDuration", 1.5f);
}

void Player::ApplyGlobalVariables() {
	GlobalVariables* gv = GlobalVariables::GetInstance();
	const char* group = "Player";
	initialHp_ = gv->GetFloatValue(group, "InitialHP", 100.0f);
	damagePerHit_ = gv->GetFloatValue(group, "DamagePerHit", 100.0f);
	collisionRadius_ = gv->GetFloatValue(group, "CollisionRadius", 0.5f);
	SetSphere({ collisionRadius_ });
	bulletSpeed_ = gv->GetFloatValue(group, "BulletSpeed", 7.0f);
	cooldownDuration_ = gv->GetFloatValue(group, "CooldownDuration", 0.1f);
	maxHomingAmmo_ = (std::max)(1, static_cast<int>(gv->GetIntValue(group, "MaxHomingAmmo", 5)));
	homingRechargeTime_ = (std::max)(0.05f, gv->GetFloatValue(group, "HomingRechargeTime", 2.0f));
	dissolveDuration_ = (std::max)(0.05f, gv->GetFloatValue(group, "DissolveDuration", 1.5f));
}

void Player::SetHomingRechargeTime(float time) {
	homingRechargeTime_ = (std::max)(0.05f, time);
	GlobalVariables::GetInstance()->SetValue("Player", "HomingRechargeTime", homingRechargeTime_);
}






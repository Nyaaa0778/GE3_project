#include "GamePlayScene.h"

#include <MyEngine.h>
#include "PostProcessRenderer.h"
#include "PostProcessEffects.h"
#include "CrtTransition.h"
#include "GameOverUI.h"
#include "GameClearUI.h"
#include "HomingAmmoUI.h"
#include "TextureManager.h"
#include "Input.h"

#include "LevelLoader.h"
#include "Level.h"

#include "MathUtility.h"
#include "LightManager.h"

#include "LockOn.h"
#include "Player.h"
#include "Reticle.h"
#include "IPlayerBullet.h"
#include "EnemyBase.h"
#include "RailCameraController.h"
#include "Skydome.h"
#include "RusherEnemy.h"
#include "FormationDroneEnemy.h"
#include "CounterEnemy.h"
#include "CounterBullet.h"
#include "Shockwave.h"
#include "Collider.h"
#include "Shake.h"
#include "Goal.h"
#include "TimeManager.h"
#include "Sprite.h"
#include "CityBackground.h"
#include <numbers>
#include "WinApp.h"

using namespace MyEngine;

using namespace MathUtility;

namespace {
	constexpr float kPi = std::numbers::pi_v<float>;
	constexpr float kTwoPi = 2.0f * std::numbers::pi_v<float>;

	// ステージ・カメラ・ゴールのデフォルト定数
	constexpr float kDefaultCameraFarClip = 600.0f;
	constexpr float kDefaultRailSpeed = 0.32f;
	constexpr float kFallbackGoalBaseZ = 150.0f;
	constexpr float kDefaultCounterShotSpeed = 52.0f;

	// 自機崩壊・マテリアライズ演出のしきい値
	constexpr float kOuterBreakThreshold = 0.35f;
	constexpr float kMiddleBreakThreshold = 0.68f;
	constexpr float kCoreBreakThreshold = 0.98f;
	constexpr float kMaterializeCompleteThreshold = 0.98f;

	// ドローン編隊パターンの基準パラメータ
	constexpr float kDronePhaseStep = 0.45f;
	constexpr float kDroneBaseAmp = 4.0f;
	constexpr float kDroneBaseFreq = 2.5f;
	constexpr float kDroneDefaultLifeTime = 12.0f;
	constexpr int kDefaultDroneCount = 4;

	constexpr float kSineWaveSpacingX = 2.0f;
	constexpr float kSineWaveSpacingZ = 3.0f;
	constexpr float kSineWaveBaseSpeed = 18.0f;
	constexpr float kSineWaveBaseAmp = 4.0f;
	constexpr float kSineWaveBaseFreq = 2.0f;

	constexpr float kCircleSpacingZ = 2.5f;
	constexpr float kCircleBaseSpeed = 14.0f;
	constexpr float kCircleBaseAmp = 5.0f;
	constexpr float kCircleBaseFreq = 2.5f;

	constexpr float kSlalomSpacingY = 0.8f;
	constexpr float kSlalomSpacingZ = 3.5f;
	constexpr float kSlalomBaseSpeed = 20.0f;
	constexpr float kSlalomBaseAmp = 6.0f;
	constexpr float kSlalomBaseFreq = 2.0f;

	constexpr float kFigureEightSpacingZ = 3.0f;
	constexpr float kFigureEightBaseSpeed = 15.0f;
	constexpr float kFigureEightBaseAmp = 5.0f;
	constexpr float kFigureEightBaseFreq = 2.0f;
}

GamePlayScene::GamePlayScene() = default;
GamePlayScene::~GamePlayScene() = default;

void GamePlayScene::Initialize() {
	// 調整パラメータの登録と初期適用
	RegisterGlobalVariables();
	ApplyGlobalVariables();

	GlobalVariables* gv = GlobalVariables::GetInstance();
	std::string levelName = gv->GetStringValue("StageConfig", "LevelName", "stage1");
	float cameraFarClip = gv->GetFloatValue("StageConfig", "CameraFarClip", kDefaultCameraFarClip);
	float railSpeed = gv->GetFloatValue("StageConfig", "RailSpeed", kDefaultRailSpeed);
	float playerOffsetZ = gv->GetFloatValue("StageConfig", "PlayerOffsetZ", kPlayerOffsetZ);

	// カメラのインスタンス生成
	camera_ = std::make_unique<Camera>();

	// ------------------------------------
	// レベルデータのロード
	// ------------------------------------

	LevelLoader loader;
	std::unique_ptr<LevelData> levelData(loader.Load(levelName));

	// レベルオブジェクトの初期化
	level_ = std::make_unique<Level>();
	level_->Initialize(levelData.get(), camera_.get());

	// ------------------------------------
	// カメラ
	// ------------------------------------

	level_->ApplyCameraParameters(camera_.get());
	camera_->SetFarClip(cameraFarClip); // 奥行きを出すためファークリップを大幅拡張 (100m -> 600m)
	camera_->CalculateMatrix();
	camera_->CreateConstantBuffer();

	// レールカメラ
	railCamera_ = std::make_unique<RailCameraController>();
	railCamera_->Initialize(camera_.get(), levelData->railSpline, levelName);
	railCamera_->SetSpeed(railSpeed);

	// デバッグカメラ
	debugCamera_ = std::make_unique<DebugCamera>();
	debugCamera_->Initialize();
	debugCamera_->SetRotate(camera_->GetRotate());
	debugCamera_->SetTranslate(camera_->GetTranslate());
	debugCamera_->SetFarClip(cameraFarClip);
	debugCamera_->CalculateMatrix();
	debugCamera_->CreateConstantBuffer();

	// ------------------------------------
	// ライト
	// ------------------------------------
	level_->ApplyLightParameters();

	// 平行光源を設定
	LightManager* lightManager = LightManager::GetInstance();
	lightManager->SetDirectionalLightColor(gv->GetVector4Value("StageConfig", "DirLightColor", {1.0f, 1.0f, 1.0f, 1.0f}));
	lightManager->SetDirectionalLightDirection(gv->GetVector3Value("StageConfig", "DirLightDirection", {0.0f, -1.0f, 0.5f}));
	lightManager->SetDirectionalLightIntensity(gv->GetFloatValue("StageConfig", "DirLightIntensity", 1.0f));

	// ------------------------------------
	// 自機
	// ------------------------------------

	// モデル
	playerModel_ = std::make_unique<Object3d>();
	playerModel_->Initialize("sphere");
	playerModel_->SetCamera(camera_.get());
	playerModel_->SetLightingType(LightingType::kHalfLambert);

	// スポーナーからパラメータを1行で取得し、プレイヤーを初期化
	const LevelData::SpawnerData* spawner = level_->GetSpawner("PlayerSpawn");

	// インスタンス生成
	player_ = std::make_unique<Player>();
	// 初期化
	player_->Initialize(spawner->translation, playerModel_.get(), camera_.get());
	player_->GetWorldTransform()->rotation = spawner->rotation;
	player_->GetWorldTransform()->scale = spawner->scaling;
	player_->SetParent(railCamera_->GetWorldTransform());
	player_->GetWorldTransform()->translation.z = playerOffsetZ;

	// ------------------------------------
	// ロックオン
	// ------------------------------------

	lockOn_ = std::make_unique<LockOn>();
	lockOn_->Initialize();
	player_->SetLockOn(lockOn_.get());

	// ------------------------------------
	// 敵
	// ------------------------------------

	// モデル
	enemyModel_ = std::make_unique<Object3d>();
	enemyModel_->Initialize("cube");
	enemyModel_->SetCamera(camera_.get());
	enemyModel_->SetLightingType(LightingType::kHalfLambert);

	// Spawnerデータから "Enemy" という名前が含まれるものをすべて取得して出現待ちリストに格納
	pendingEnemies_ = level_->GetSpawners("Enemy");

	// ------------------------------------
	// 背景 (黒スプライト & サイバー都市)
	// ------------------------------------

	backgroundSprite_ = std::make_unique<Sprite>();
	backgroundSprite_->Initialize("white.png", {0.0f, 0.0f}, {0.0f, 0.0f});
	backgroundSprite_->SetSize({static_cast<float>(WinApp::kClientWidth), static_cast<float>(WinApp::kClientHeight)});
	backgroundSprite_->SetColor({0.0f, 0.0f, 0.0f, 1.0f});

	cityBackground_ = std::make_unique<CityBackground>();
	float roadHalfWidth = gv->GetFloatValue("StageConfig", "CityRoadHalfWidth", 20.0f);
	float buildingInterval = gv->GetFloatValue("StageConfig", "CityBuildingInterval", 8.0f);
	float extraEndMargin = gv->GetFloatValue("StageConfig", "CityExtraEndMargin", 150.0f);
	float fogNear = gv->GetFloatValue("StageConfig", "CityFogNear", 80.0f);
	float fogFar = gv->GetFloatValue("StageConfig", "CityFogFar", 300.0f);
	if (railCamera_ && !railCamera_->GetControlPoints().empty()) {
		// コース（スプライン軌道）に沿ってゴール地点までビル群を生成
		cityBackground_->InitializeAlongPath(camera_.get(), railCamera_->GetControlPoints(), roadHalfWidth, buildingInterval, extraEndMargin, fogNear, fogFar);
	} else {
		cityBackground_->Initialize(camera_.get(), -20.0f, 320.0f, 65, roadHalfWidth, 200.0f, fogNear, fogFar);
	}
	cityBackground_->SetScrollSpeed(0.0f); // レール移動するため静止配置

	// 画面シェイク
	shake_ = std::make_unique<Shake>();
	// ノイズテクスチャを事前にロードしてキャッシュしておく
	TextureManager::GetInstance()->LoadTexture("resources/sprites/noise0.png");
	TextureManager::GetInstance()->LoadTexture("resources/sprites/noise1.png");

	// ------------------------------------
	// ゴール初期化
	// ------------------------------------
	goal_ = std::make_unique<Goal>();
	Vector3 goalPos = {0.0f, 0.0f, 150.0f + playerOffsetZ};
	if (railCamera_)
	{
		// カメラ末尾到達時に自機（カメラ前方 playerOffsetZ）がジャスト到達する位置にゴールを配置
		goalPos = railCamera_->CalculateGoalPosition(playerOffsetZ);
		// レールカメラのループをオフにしてゴール地点で停止するようにする
		railCamera_->SetIsLoop(false);
	}
	goal_->Initialize(goalPos, camera_.get());
	if (cityBackground_)
	{
		goal_->SetFog(cityBackground_->GetFogNear(), cityBackground_->GetFogFar());
	}

	isGoalReached_ = false;
	clearWaitTimer_ = 0.0f;
	clearStep_ = ClearStep::kHitStop;
	clearStepTimer_ = 0.0f;

	// ゲート破砕SE（パリンッ！というガラスの割れる音）のロード
	gateShatterSeHandle_ = AudioManager::LoadAudio("gateShatter.wav", SoundGroup::SE);

	// パーティクルグループの作成と初期クリア
	ParticleManager::GetInstance()->CreateParticleGroup("CircleParticle", "resources/sprites/circle.png", ParticleManager::ParticleShape::kPlane);
	ParticleManager::GetInstance()->CreateParticleGroup("BulletTrail", "resources/sprites/circle.png", ParticleManager::ParticleShape::kPlane, ParticleManager::ShaderType::kBulletTrail);
	ParticleManager::GetInstance()->CreateParticleGroup("DigitalGlitchBox", "resources/sprites/white.png", ParticleManager::ParticleShape::kBox);
	ParticleManager::GetInstance()->ClearAllParticles();

	// ------------------------------------
	// UI
	// ------------------------------------
	Vector2 hpBarPos = gv->GetVector2Value("GamePlayUI", "HpBarPos", { 10.0f, 10.0f });
	float hpBarHeight = gv->GetFloatValue("GamePlayUI", "HpBarHeight", 40.0f);
	float hpBarWidthPerHp = gv->GetFloatValue("GamePlayUI", "HpBarWidthPerHp", 4.0f);

	uiPlayerHp_ = std::make_unique<Sprite>();
	uiPlayerHp_->Initialize("white.png", hpBarPos, {0.0f, 0.0f});
	uiPlayerHp_->SetSize({player_->GetHP() * hpBarWidthPerHp, hpBarHeight});

	// ホーミング弾残弾 & リチャージUI
	Vector2 homingUIPos = gv->GetVector2Value("GamePlayUI", "HomingAmmoUIPos", { 12.0f, 58.0f });
	homingAmmoUI_ = std::make_unique<HomingAmmoUI>();
	homingAmmoUI_->Initialize(homingUIPos);

	// スコアの初期化
	score_ = 0;
	prevScore_ = -1;
	uiScoreDigits_.resize(kMaxScoreDigits);
	Vector2 scoreStartPos = gv->GetVector2Value("GamePlayUI", "ScoreStartPos", { 1260.0f, 20.0f });
	Vector2 scoreDigitSize = gv->GetVector2Value("GamePlayUI", "ScoreDigitSize", { 24.0f, 48.0f });
	float startX = scoreStartPos.x; // 右端の基準位置
	float startY = scoreStartPos.y; // 上端の基準位置
	float digitWidth = scoreDigitSize.x; // 数字の幅
	float digitHeight = scoreDigitSize.y; // 数字の高さ
	for (int i = 0; i < kMaxScoreDigits; ++i)
	{
		uiScoreDigits_[i] = std::make_unique<Sprite>();
		// 右から左に向かって桁を並べる (1桁目は一番右)
		Vector2 pos = {startX - (i + 1) * digitWidth, startY};
		uiScoreDigits_[i]->Initialize("numbers/0.png", pos, {0.0f, 0.0f});
		uiScoreDigits_[i]->SetSize({digitWidth, digitHeight});
	}

	// ------------------------------------
	// フェードアウト用スプライト
	// ------------------------------------
	fadeSprite_ = std::make_unique<Sprite>();
	fadeSprite_->Initialize("white.png", {0.0f, 0.0f}, {0.0f, 0.0f});
	fadeSprite_->SetSize({static_cast<float>(WinApp::kClientWidth), static_cast<float>(WinApp::kClientHeight)});
	fadeSprite_->SetColor({0.0f, 0.0f, 0.0f, 0.0f});
	fadeAlpha_ = 0.0f;
	gameOverWaitTimer_ = 0.0f;

	// ------------------------------------
	// ゲームオーバー演出UI
	// ------------------------------------
	gameOverUI_ = std::make_unique<GameOverUI>();
	gameOverUI_->Initialize();
	isPlayerDestroyEffectTriggered_ = false;
	isOuterBreakTriggered_ = false;
	isMiddleBreakTriggered_ = false;
	isCoreBreakTriggered_ = false;

	// ------------------------------------
	// ゲームクリア演出UI
	// ------------------------------------
	gameClearUI_ = std::make_unique<GameClearUI>();
	gameClearUI_->Initialize();
	killedEnemyCount_ = 0;

	// ------------------------------------
	// ステージ開始演出の初期化 (Phase::kLeady)
	// ------------------------------------
	introCameraTimer_ = 0.0f;
	playerMaterializeTimer_ = 0.0f;
	if (railCamera_)
	{
		railCamera_->SetIsPlaying(false);
		railCamera_->SetSplineTime(0.0f);
	}
	if (player_)
	{
		player_->SetMaterializeProgress(0.0f);
		player_->SetReticleVisible(false);
	}
	playerMaterializedEffectTriggered_ = false;
	phase_ = Phase::kLeady;
	UpdateIntroCamera();
}

void GamePlayScene::Update() {
	// 調整パラメータを毎フレーム同期（ImGui編集をリアルタイム反映）
	ApplyGlobalVariables();

	// ------------------------------------
	// デバッグ・ショートカット: Tキーでタイトル画面へ遷移（CRT画面遷移演出）
	// ------------------------------------
	Input* input = Input::GetInstance();

	// ------------------------------------
	// ImGui
	// ------------------------------------
#ifdef USE_IMGUI
	UpdateImGui();
#endif


	// ------------------------------------
	// カメラ
	// ------------------------------------

	if (railCamera_)
	{
		// イントロ中やゲームオーバー時はレールカメラの自動進行を停止
		if (phase_ != Phase::kGameOver && phase_ != Phase::kLeady)
		{
			railCamera_->Update(!useDebugCamera_);
		}
		else if (phase_ == Phase::kGameOver && !useDebugCamera_)
		{
			// ゲームオーバー時は進行は停止するが、カメラの基準姿勢を同期して位置を固定
			camera_->matWorld = railCamera_->GetWorldTransform()->matWorld;
			camera_->matView = MathUtility::MakeInverseMatrix(camera_->matWorld);
			camera_->UpdateViewProjection();
		}
	}
	if (useDebugCamera_)
	{
		debugCamera_->Update(camera_.get());
	}

#ifdef USE_IMGUI
	if (railCamera_ && phase_ != Phase::kGameOver)
	{
		railCamera_->DrawDebugSpline();
	}
#endif

	// 画面シェイクの更新と適用
	if (shake_)
	{
		shake_->Update(TimeManager::GetInstance()->GetDeltaTime());
		// イントロ時以外はカメラの揺れを反映（ゲームオーバー時の撃破衝撃シェイクも適用）
		if (phase_ != Phase::kLeady && !useDebugCamera_)
		{
			if (shake_->IsActive())
			{
				Vector3 offset = shake_->GetOffset();
				// 基準姿勢からオフセットを加算（累積加算による破綻・ブレを防止）
				if (railCamera_)
				{
					camera_->matWorld = railCamera_->GetWorldTransform()->matWorld;
				}
				camera_->matWorld.m[3][0] += offset.x;
				camera_->matWorld.m[3][1] += offset.y;
				camera_->matWorld.m[3][2] += offset.z;

				camera_->matView = MathUtility::MakeInverseMatrix(camera_->matWorld);
				camera_->UpdateViewProjection();
			}
		}
	}

	// プレイヤーが死亡している場合はゲームオーバーへ移行
	if (phase_ == Phase::kPlay && player_ && !player_->IsAlive())
	{
		ChangePhase(Phase::kGameOver);
	}

	if (phase_ == Phase::kLeady)
	{
		// ------------------------------------
		// ステージ開始演出フェーズ (kLeady)
		// ゴール手前・高所からスタート地点を見下ろすカメラワーク
		// ------------------------------------
		UpdateIntroCamera();

		// 自機はアニメーションのみ更新
		if (player_)
		{
			player_->UpdateAnimationOnly();
		}

		// ゴールのアニメーション更新
		if (goal_)
		{
			goal_->Update();
		}

		// 背景とレベルオブジェクトの更新
		level_->Update();
		if (backgroundSprite_)
		{
			backgroundSprite_->Update();
		}
		if (cityBackground_)
		{
			cityBackground_->SetCamera(camera_.get());
			cityBackground_->Update();
		}
		ParticleManager::GetInstance()->Update(camera_->GetViewMatrix(), camera_->GetProjectionMatrix());

		// SPACEキーまたはゲームパッドAボタンで演出スキップ
		if (input->TriggerKey(DIK_SPACE) || input->TriggerButton(XINPUT_GAMEPAD_A))
		{
			ChangePhase(Phase::kPlay);
			return;
		}
	}
	else if (phase_ == Phase::kPlay)
	{
		// 自機のワールド座標を最新フレームのレールカメラに同期してからゴール接近・衝突を判定
		if (player_)
		{
			player_->GetWorldTransform()->UpdateMatrix();
		}

		// ------------------------------------
		// ゴール接近判定：近づくとコースを塞ぐように「GOAL」ホログラムゲートが出現！
		// ------------------------------------
		if (goal_ && player_)
		{
			Vector3 playerPos = player_->GetWorldPosition();
			Vector3 goalPos = goal_->GetWorldPosition();
			float distToGoal = Length(goalPos - playerPos);

			float goalAppearDist = GlobalVariables::GetInstance()->GetFloatValue("StageConfig", "GoalAppearDistance", kGoalAppearDistance);
			if (distToGoal <= goalAppearDist && !goal_->IsAppearingOrAppeared())
			{
				goal_->TriggerAppear();

				// ホログラムゲート展開開始時のサイバースキャン粒子エフェクト
				for (int i = 0; i < 28; ++i)
				{
					float rx = (static_cast<float>(rand()) / RAND_MAX - 0.5f) * 30.0f;
					float ry = (static_cast<float>(rand()) / RAND_MAX - 0.5f) * 9.0f;
					Vector3 emitPos = { goalPos.x + rx, goalPos.y + ry, goalPos.z };
					Vector3 emitVel = { 0.0f, (ry >= 0.0f ? 2.5f : -2.5f), -3.0f };
					Vector4 emitCol = ((i % 2) == 0)
						? Vector4{ 0.1f, 0.95f, 1.0f, 0.95f }
						: Vector4{ 0.3f, 1.0f, 0.35f, 0.95f };
					ParticleManager::GetInstance()->Emit("DigitalGlitchBox", emitPos, emitVel, emitCol, { 0.22f, 0.22f, 0.22f }, 0.55f, 1);
				}
			}

			goal_->Update(1.0f);
		}

		// ------------------------------------
		// ゴール激突判定（レールカメラ末尾到達 または 自機とホログラムゲートの衝突判定）
		// ------------------------------------
		bool reachedGoal = false;

		if (railCamera_ && !railCamera_->GetIsLoop())
		{
			float maxTime = static_cast<float>((std::max) (0ULL, railCamera_->GetControlPoints().size()) - 1);
			if (railCamera_->GetSplineTime() >= maxTime)
			{
				reachedGoal = true;
			}
		}

		if (player_ && goal_)
		{
			if (Collision::CheckCollision(player_.get(), goal_.get()))
			{
				reachedGoal = true;
			}
		}

		// ゲートに激突した瞬間、クリア演出フェーズ（ヒットストップ ➔ ガラス破砕＆ボクセル突破）へ移行！
		if (reachedGoal)
		{
			if (railCamera_ && !railCamera_->GetIsLoop())
			{
				float maxTime = static_cast<float>((std::max) (0ULL, railCamera_->GetControlPoints().size()) - 1);
				railCamera_->SetSplineTime(maxTime);
				railCamera_->Update(!useDebugCamera_);
			}
			if (player_)
			{
				player_->UpdateAnimationOnly();
			}
			ChangePhase(Phase::kClear);
			return;
		}

		// ------------------------------------
		// 自機 & 敵 & 衝突判定
		// ------------------------------------
		if (!isGoalReached_)
		{
			// 敵の発生タイミング判定 (タイムライン制御)
			if (railCamera_)
			{
				float currentSplineTime = railCamera_->GetSplineTime();
				for (auto it = pendingEnemies_.begin(); it != pendingEnemies_.end(); )
				{
					if (currentSplineTime >= it->spawnTime)
					{
						SpawnEnemyFromSpawner(*it);
						it = pendingEnemies_.erase(it);
					}
					else
					{
						++it;
					}
				}
			}

			std::list<EnemyBase*> activeEnemies;
			for (const auto& enemy : enemies_)
			{
				if (enemy->IsAlive())
				{
					activeEnemies.push_back(enemy.get());
				}
			}
			player_->Update(activeEnemies);

			for (auto& enemy : enemies_)
			{
				enemy->Update();
			}

			// 跳ね返し弾の更新
			for (auto& counterBullet : counterBullets_)
			{
				counterBullet->Update();
			}

			CheckAllCollisions();

			// 衝突判定・攻撃によって発生したカウンター跳ね返し弾・敵攻撃弾を回収・生成
			if (player_)
			{
				Vector3 playerPos = player_->GetWorldPosition();
				for (auto& enemy : enemies_)
				{
					Vector3 shotOrigin{};
					float shotSpeed = 52.0f;
					while (enemy->ConsumeCounterShotRequest(shotOrigin, shotSpeed))
					{
						auto reflected = std::make_unique<CounterBullet>();
						reflected->Initialize(camera_.get(), shotOrigin, playerPos, shotSpeed);
						counterBullets_.push_back(std::move(reflected));

						// 弾かれた瞬間の手応えマイクロシェイク
						if (shake_)
						{
							GlobalVariables* gv = GlobalVariables::GetInstance();
							shake_->Start(
								gv->GetFloatValue("SceneSequence", "ReflectShakeDuration", 0.10f),
								gv->GetFloatValue("SceneSequence", "ReflectShakeMagnitude", 0.14f)
							);
						}
					}
				}
			}

			counterBullets_.remove_if([](const std::unique_ptr<CounterBullet>& bullet) {
				return bullet->IsDead();
			});

			// 衝突判定によってプレイヤーが撃破された場合、直ちにゲームオーバーへ移行してフレームを終了
			if (!player_->IsAlive())
			{
				ChangePhase(Phase::kGameOver);
				return;
			}

			for (auto it = enemies_.begin(); it != enemies_.end(); )
			{
				// 撃破トリガー（演出開始時に1回だけ処理：出現演出中 kSpawning は対象外）
				if (((*it)->IsDying() || (*it)->IsDead()) && !(*it)->HasGivenScore())
				{
					(*it)->SetScoreGiven(true);

					// PlayerBulletに当たって死んだときのみスコア加算および撃破演出を実行
					if ((*it)->IsKilledByPlayerBullet())
					{
						// スコア加算
						score_ += (*it)->GetScore();
						killedEnemyCount_++;

						// 敵撃破時の衝撃波エフェクト生成
						auto shockwave = std::make_unique<Shockwave>();
						shockwave->Initialize(camera_.get(), (*it)->GetWorldPosition());
						shockwaves_.push_back(std::move(shockwave));

						// 撃破時のマイクロシェイク
						if (shake_)
						{
							GlobalVariables* gv = GlobalVariables::GetInstance();
							shake_->Start(
								gv->GetFloatValue("SceneSequence", "KillShakeDuration", 0.15f),
								gv->GetFloatValue("SceneSequence", "KillShakeMagnitude", 0.35f)
							);
						}
					}
				}

				// 死亡演出が完全に終わった敵を削除
				if ((*it)->IsDead())
				{
					it = enemies_.erase(it);
				}
				else
				{
					++it;
				}
			}

			for (auto& shockwave : shockwaves_)
			{
				shockwave->Update();
			}
			shockwaves_.remove_if([](const std::unique_ptr<Shockwave>& shockwave) {
				return shockwave->IsFinished();
								  });

			if (lockOn_)
			{
				// LockOn::Update が求める「生ポインタのリスト」をその場で作成
				std::list<EnemyBase*> enemyPtrs;
				for (const auto& enemy : enemies_)
				{
					enemyPtrs.push_back(enemy.get());
				}

				// プレイヤー、作成した生ポインタリスト、カメラを渡して更新
				lockOn_->Update(player_.get(), enemyPtrs, camera_.get());
			}
		}

		// ------------------------------------
		// オブジェクト
		// ------------------------------------

		level_->Update();

		// ------------------------------------
		// 背景更新
		// ------------------------------------

		if (backgroundSprite_) {
			backgroundSprite_->Update();
		}
		if (cityBackground_) {
			cityBackground_->SetCamera(camera_.get());
			cityBackground_->Update();
		}

		// ------------------------------------
		// パーティクルの更新
		// ------------------------------------
		ParticleManager::GetInstance()->Update(camera_->GetViewMatrix(), camera_->GetProjectionMatrix());

		// 生存中かつHPが20以下の時に Vignetting 赤点滅を適用
		if (player_->IsAlive() && player_->GetHP() <= 20.0f)
		{
			PostProcessRenderer::GetInstance()->SetMode(PostProcessRenderer::PostProcessMode::kVignetting);

			// 点滅の計算 (サイン波を用いて明滅)
			static float vignetteTimer = 0.0f;
			vignetteTimer += 0.1f; // 点滅スピード

			float t = (sinf(vignetteTimer) + 1.0f) * 0.5f; // 0.0f 〜 1.0f のサイン波
			float red = 0.3f + t * 0.7f; // 最小0.3から最大1.0の赤さ
			PostProcessRenderer::GetInstance()->SetVignetteColor({red, 0.0f, 0.0f, 1.0f});
		} else
		{
			// HPが20より大きくなった、または死亡時は Vignetting モードを解除して通常状態にする
			if (PostProcessRenderer::GetInstance()->GetMode() == PostProcessRenderer::PostProcessMode::kVignetting)
			{
				PostProcessRenderer::GetInstance()->SetMode(PostProcessRenderer::PostProcessMode::kNormal);
			}
		}
	}
	else if (phase_ == Phase::kClear)
	{
		// ------------------------------------
		// クリアフェーズ（セキュリティゲート激突 ➔ ヒットストップ ➔ ガラス破砕＆ボクセル突破 ➔ リザルトUI）
		// ------------------------------------

		// ヴィネットが残っていれば確実に消去
		if (PostProcessRenderer::GetInstance()->GetMode() == PostProcessRenderer::PostProcessMode::kVignetting)
		{
			PostProcessRenderer::GetInstance()->SetMode(PostProcessRenderer::PostProcessMode::kNormal);
		}

		float dt = TimeManager::GetInstance()->GetDeltaTime();
		clearStepTimer_ += dt;

		float timeScale = 1.0f;

		// ================================================================
		// ステップ1: ゲート激突瞬間のスローモーション（ヒットストップ）
		// ================================================================
		if (clearStep_ == ClearStep::kHitStop)
		{
			// 画面全体を一瞬スローモーションにする
			timeScale = 0.06f;

			float hitStopDur = (std::max)(0.05f, GlobalVariables::GetInstance()->GetFloatValue("SceneSequence", "ClearHitStopDuration", kClearHitStopDuration));
			float hitStopProgress = (std::clamp)(clearStepTimer_ / hitStopDur, 0.0f, 1.0f);

			// スローモーション中にカメラがわずかにズームインし、自機が光の壁へめり込む緊張感を演出
			if (camera_)
			{
				float targetFov = introEndFov_ - 0.065f * hitStopProgress;
				camera_->SetFovY(targetFov);
			}
			if (railCamera_)
			{
				railCamera_->GetWorldTransform()->translation = clearImpactCamPos_ + clearForwardDir_ * (0.45f * hitStopProgress);
				railCamera_->GetWorldTransform()->UpdateMatrix();
			}

			// 激突箇所からパチパチと散る高圧スパーク粒子
			if (player_ && (rand() % 2 == 0))
			{
				Vector3 pPos = player_->GetWorldPosition();
				Vector3 sparkVel = {
					(static_cast<float>(rand()) / RAND_MAX - 0.5f) * 3.5f,
					(static_cast<float>(rand()) / RAND_MAX - 0.5f) * 3.5f,
					-1.5f
				};
				ParticleManager::GetInstance()->Emit("CircleParticle", pPos, sparkVel, { 0.7f, 1.0f, 1.0f, 1.0f }, { 0.16f, 0.16f, 0.16f }, 0.25f, 1);
			}

			// ヒットストップ終了 ➔ ガラス破砕＆サイバーボクセル飛散へ！
			if (clearStepTimer_ >= hitStopDur)
			{
				clearStep_ = ClearStep::kGateShatter;
				clearStepTimer_ = 0.0f;

				// 1. 「パリンッ！」という爽快なガラス破砕サウンドを再生
				if (gateShatterSeHandle_ != 0)
				{
					AudioManager::PlayOneShot(gateShatterSeHandle_, 1.0f);
				}

				// 2. ホログラムゲート＆「GOAL」文字を無数の3Dサイバー発光ボクセルとして前方へ爆散！
				Vector3 impactPos = player_ ? player_->GetWorldPosition() : (goal_ ? goal_->GetWorldPosition() : Vector3{ 0.0f, 0.0f, 0.0f });
				if (goal_)
				{
					goal_->Shatter(impactPos, clearForwardDir_);
				}

				// 3. ソリッド発光キューブ（DigitalGlitchBox）＆光結晶シャードを前方へ大量放出
				Vector3 gateCenter = goal_ ? goal_->GetWorldPosition() : impactPos;
				for (int i = 0; i < 96; ++i)
				{
					// ゲート壁面全体＆激突中心から発生
					float spawnX = (i < 36)
						? ((static_cast<float>(rand()) / RAND_MAX - 0.5f) * 5.5f + (impactPos.x - gateCenter.x))
						: ((static_cast<float>(rand()) / RAND_MAX - 0.5f) * 30.0f);
					float spawnY = (i < 36)
						? ((static_cast<float>(rand()) / RAND_MAX - 0.5f) * 3.5f + (impactPos.y - gateCenter.y))
						: ((static_cast<float>(rand()) / RAND_MAX - 0.5f) * 9.5f);

					Vector3 boxPos = { gateCenter.x + spawnX, gateCenter.y + spawnY, gateCenter.z + (static_cast<float>(rand()) / RAND_MAX - 0.5f) * 0.5f };

					float fwdSpeed = 14.0f + (static_cast<float>(rand()) / RAND_MAX) * 26.0f;
					Vector3 boxVel = clearForwardDir_ * fwdSpeed + Vector3{
						spawnX * 1.35f + (static_cast<float>(rand()) / RAND_MAX - 0.5f) * 6.0f,
						spawnY * 1.35f + (static_cast<float>(rand()) / RAND_MAX - 0.5f) * 6.0f,
						0.0f
					};

					Vector4 boxCol;
					int cType = i % 5;
					if (cType == 0)      boxCol = { 0.10f, 0.96f, 1.00f, 1.0f }; // エレクトリックシアン
					else if (cType == 1) boxCol = { 0.35f, 1.00f, 0.30f, 1.0f }; // エレクトリックライム
					else if (cType == 2) boxCol = { 1.00f, 0.22f, 0.88f, 1.0f }; // ネオンマゼンタ
					else if (cType == 3) boxCol = { 1.00f, 0.92f, 0.25f, 1.0f }; // ソーラーゴールド
					else                 boxCol = { 1.00f, 1.00f, 1.00f, 1.0f }; // ブリリアントホワイト

					float boxScale = 0.18f + (static_cast<float>(rand()) / RAND_MAX) * 0.26f;
					ParticleManager::GetInstance()->Emit("DigitalGlitchBox", boxPos, boxVel, boxCol, { boxScale, boxScale, boxScale }, 1.25f, 1);
				}

				// キラキラと輝くガラス破片スパーク粒子 (64個)
				for (int i = 0; i < 64; ++i)
				{
					float angle = (static_cast<float>(i) / 64.0f) * kTwoPi;
					float radial = 3.0f + (static_cast<float>(rand()) / RAND_MAX) * 14.0f;
					float fwdSpeed = 12.0f + (static_cast<float>(rand()) / RAND_MAX) * 24.0f;
					Vector3 vel = clearForwardDir_ * fwdSpeed + Vector3{
						std::cos(angle) * radial,
						std::sin(angle) * radial,
						0.0f
					};
					Vector4 col = ((i % 2) == 0)
						? Vector4{ 0.4f, 1.0f, 1.0f, 1.0f }
						: Vector4{ 1.0f, 1.0f, 1.0f, 1.0f };
					ParticleManager::GetInstance()->Emit("CircleParticle", impactPos, vel, col, { 0.22f, 0.22f, 0.22f }, 0.85f, 1);
				}

				// 激突ポイントから広がる衝撃波リング
				auto shockwave = std::make_unique<Shockwave>();
				shockwave->Initialize(camera_.get(), impactPos);
				shockwaves_.push_back(std::move(shockwave));

				// ゲート突破の手応えを強調するカメラシェイク
				if (shake_)
				{
					shake_->Start(0.42f, 0.35f);
				}
			}
		}
		// ================================================================
		// ステップ2: パリンッ！と割れたゲートを自機が突っ切る演出
		// ================================================================
		else if (clearStep_ == ClearStep::kGateShatter)
		{
			timeScale = 1.0f;
			float shatterDur = (std::max)(0.05f, GlobalVariables::GetInstance()->GetFloatValue("SceneSequence", "ClearShatterDuration", kClearShatterDuration));
			float shatterT = (std::clamp)(clearStepTimer_ / shatterDur, 0.0f, 1.0f);
			float easeOut = 1.0f - (1.0f - shatterT) * (1.0f - shatterT) * (1.0f - shatterT);

			// カメラ＆自機が破砕されたゲートを勢いよく前方へ突き抜ける！
			if (railCamera_)
			{
				railCamera_->GetWorldTransform()->translation = clearImpactCamPos_ + clearForwardDir_ * (0.45f + 11.5f * easeOut);
				railCamera_->GetWorldTransform()->UpdateMatrix();
			}

			// 突破瞬間にFOVがワイドに弾けてから通常視野角へ滑らかに戻る（スピード感の強調）
			if (camera_)
			{
				float fovKick = std::sin(shatterT * kPi) * (1.0f - shatterT * 0.5f);
				camera_->SetFovY(introEndFov_ + 0.085f * fovKick);
			}

			// 突破演出が完了したら STAGE CLEAR リザルト画面を開始
			if (clearStepTimer_ >= shatterDur)
			{
				clearStep_ = ClearStep::kClearUI;
				clearStepTimer_ = 0.0f;
				if (camera_)
				{
					camera_->SetFovY(introEndFov_);
				}
				if (gameClearUI_)
				{
					gameClearUI_->Start(score_, killedEnemyCount_);
				}
			}
		}
		// ================================================================
		// ステップ3: STAGE CLEAR リザルトUI表示＆操作受付
		// ================================================================
		else if (clearStep_ == ClearStep::kClearUI)
		{
			// リザルト画面の背後では発光ボクセルがゆったりと漂い続ける
			timeScale = 0.35f;

			if (gameClearUI_)
			{
				gameClearUI_->Update();

				// タイトルへ戻る入力要求があったら画面遷移
				if (gameClearUI_->IsTitleRequested())
				{
					if (!CrtTransition::GetInstance()->IsTransitioning())
					{
						CrtTransition::GetInstance()->StartTransition("TITLE", PostProcessRenderer::PostProcessMode::kNormal);
					}
					return;
				}
			}
		}

		// カメラ行列の同期（突破による前進およびシェイクを反映）
		if (railCamera_ && !useDebugCamera_)
		{
			camera_->matWorld = railCamera_->GetWorldTransform()->matWorld;
			if (shake_ && shake_->IsActive())
			{
				Vector3 offset = shake_->GetOffset();
				camera_->matWorld.m[3][0] += offset.x;
				camera_->matWorld.m[3][1] += offset.y;
				camera_->matWorld.m[3][2] += offset.z;
			}
			camera_->matView = MathUtility::MakeInverseMatrix(camera_->matWorld);
			camera_->UpdateViewProjection();
		}

		// 1. ゴールオブジェクト（亀裂・3D発光ボクセル飛散）の更新
		if (goal_)
		{
			goal_->Update(timeScale);
		}

		// 2. 自機の更新（アニメーションとトランスフォームの更新）
		if (player_)
		{
			player_->UpdateAnimationOnly();
		}

		// 3. 衝撃波エフェクトの更新
		for (auto& shockwave : shockwaves_)
		{
			shockwave->Update();
		}
		shockwaves_.remove_if([](const std::unique_ptr<Shockwave>& shockwave) {
			return shockwave->IsFinished();
		});

		// 4. 背景都市・オブジェクト・パーティクルの更新
		level_->Update();
		if (backgroundSprite_)
		{
			backgroundSprite_->Update();
		}
		if (cityBackground_)
		{
			cityBackground_->SetCamera(camera_.get());
			cityBackground_->Update();
		}
		if (clearStep_ != ClearStep::kHitStop)
		{
			ParticleManager::GetInstance()->Update(camera_->GetViewMatrix(), camera_->GetProjectionMatrix());
		}
	}
	else if (phase_ == Phase::kGameOver)
	{
		// ------------------------------------
		// ゲームオーバーフェーズ
		// カメラワークと敵の動きは停止（Updateを呼ばない）
		// ステップ1: まず自機の消滅演出（ディゾルブ＋飛散粒子）を見届ける
		// ステップ2: 自機が完全に消滅した後、初めて背景を薄暗くし、GAMEOVER文字とグリッチを表示
		// ------------------------------------

		float dt = TimeManager::GetInstance()->GetDeltaTime();

		// 1. プレイヤーの更新（ディゾルブ消滅を進行させる）
		std::list<EnemyBase*> emptyEnemies;
		player_->Update(emptyEnemies);

		// ================================================================
		// ステップ1: プレイヤーの消滅演出中
		// ================================================================
		if (gameOverStep_ == GameOverStep::kPlayerDisappearing)
		{
			float threshold = player_->GetDissolveThreshold();
			Vector3 playerPos = player_->GetWorldPosition();

			// ----------------------------------------------------------------
			// 崩壊中：機体の視認性を邪魔しない、ごく控えめな火花の散り
			// ----------------------------------------------------------------
			if (threshold < 1.0f)
			{
				// 毎フレーム1個だけ微細なスパークがパチッと散る（機体の崩壊がクリアに見える）
				if (rand() % 2 == 0)
				{
					Vector3 randOffset = {
						(static_cast<float>(rand()) / RAND_MAX - 0.5f) * 0.8f,
						(static_cast<float>(rand()) / RAND_MAX - 0.5f) * 0.8f,
						(static_cast<float>(rand()) / RAND_MAX - 0.5f) * 0.8f
					};
					Vector3 vel = {
						(static_cast<float>(rand()) / RAND_MAX - 0.5f) * 1.5f,
						0.5f + (static_cast<float>(rand()) / RAND_MAX) * 1.0f,
						(static_cast<float>(rand()) / RAND_MAX - 0.5f) * 1.5f
					};
					Vector4 pColor = (threshold < 0.35f)
						? Vector4{ 0.2f, 0.95f, 1.0f, 0.8f }   // シアン火花
						: ((threshold < 0.68f)
							? Vector4{ 1.0f, 0.2f, 0.7f, 0.8f }  // マゼンタ火花
							: Vector4{ 1.0f, 0.9f, 0.3f, 0.8f }); // ゴールド火花

					ParticleManager::GetInstance()->Emit("CircleParticle", playerPos + randOffset, vel, pColor, { 0.08f, 0.08f, 0.08f }, 0.25f, 1);
				}

				// ----------------------------------------------------
				// 第1段階: 外殻（正二十面体フレーム）の崩壊時（上品に8個だけ弾ける）
				// ----------------------------------------------------
				if (threshold >= kOuterBreakThreshold && !isOuterBreakTriggered_)
				{
					isOuterBreakTriggered_ = true;
					CyberBurstEffectParam burst;
					burst.circleCount = 8;
					burst.circleMinSpeed = 2.0f;
					burst.circleSpeedRange = 2.0f;
					burst.circlePitchRange = 1.2f;
					burst.circleColors = { { 0.20f, 0.95f, 1.0f, 0.85f }, { 1.0f, 1.0f, 1.0f, 0.90f } };
					burst.circleScale = 0.10f;
					burst.circleLife = 0.35f;
					burst.boxCount = 3;
					burst.boxSpeedRange = 3.0f;
					burst.boxColor = { 0.9f, 1.0f, 1.0f, 0.8f };
					burst.boxScale = 0.10f;
					burst.boxLife = 0.35f;
					burst.shakeDuration = 0.08f;
					burst.shakeMagnitude = 0.08f;
					EmitCyberBurstEffect(playerPos, burst);
				}

				// ----------------------------------------------------
				// 第2段階: 中間層（十二面体・ジャイロリング）の崩壊時（10個だけ弾ける）
				// ----------------------------------------------------
				if (threshold >= kMiddleBreakThreshold && !isMiddleBreakTriggered_)
				{
					isMiddleBreakTriggered_ = true;
					CyberBurstEffectParam burst;
					burst.circleCount = 10;
					burst.circleMinSpeed = 2.2f;
					burst.circleSpeedRange = 2.5f;
					burst.circlePitchRange = 1.4f;
					burst.circleColors = { { 1.0f, 0.15f, 0.75f, 0.85f }, { 1.0f, 0.85f, 0.25f, 0.85f } };
					burst.circleScale = 0.11f;
					burst.circleLife = 0.35f;
					burst.boxCount = 4;
					burst.boxSpeedRange = 3.5f;
					burst.boxColor = { 1.0f, 0.3f, 0.8f, 0.8f };
					burst.boxScale = 0.11f;
					burst.boxLife = 0.35f;
					burst.shakeDuration = 0.10f;
					burst.shakeMagnitude = 0.10f;
					EmitCyberBurstEffect(playerPos, burst);
				}

				// ----------------------------------------------------
				// 第3段階: 中心核（光核・コア）の消滅時（16個の星屑が散る）
				// ----------------------------------------------------
				if (threshold >= kCoreBreakThreshold && !isCoreBreakTriggered_)
				{
					isCoreBreakTriggered_ = true;
					CyberBurstEffectParam burst;
					burst.circleCount = 16;
					burst.circleMinSpeed = 2.5f;
					burst.circleSpeedRange = 3.0f;
					burst.circlePitchRange = 1.5f;
					burst.circleColors = {
						{ 1.0f, 0.95f, 0.30f, 0.90f },
						{ 0.20f, 1.0f, 1.0f, 0.90f },
						{ 1.0f, 1.0f, 1.0f, 0.90f }
					};
					burst.circleScale = 0.12f;
					burst.circleLife = 0.45f;
					burst.boxCount = 5;
					burst.boxSpeedRange = 4.0f;
					burst.boxColor = { 1.0f, 0.95f, 0.4f, 0.85f };
					burst.boxScale = 0.12f;
					burst.boxLife = 0.40f;
					burst.shakeDuration = 0.10f;
					burst.shakeMagnitude = 0.10f;
					EmitCyberBurstEffect(playerPos, burst);
				}
			}
			else
			{
				// 自機が完全にディゾルブしきった後の余韻待機タイマー
				playerDisappearTimer_ += dt;

				float postWait = GlobalVariables::GetInstance()->GetFloatValue("SceneSequence", "PlayerDisappearPostWait", kPlayerDisappearPostWait);
				if (playerDisappearTimer_ >= postWait)
				{
					// 自機の消滅演出が完全に終了！
					// ここで初めてゲームオーバーUI（背景暗転＋GAMEOVER文字＋グリッチ）を開始
					gameOverStep_ = GameOverStep::kGameOverUI;
					if (gameOverUI_)
					{
						gameOverUI_->Start();
					}
				}
			}
		}
		// ================================================================
		// ステップ2: 自機消滅完了後 ➔ GAMEOVER演出 & 操作受付
		// ================================================================
		else if (gameOverStep_ == GameOverStep::kGameOverUI)
		{
			if (gameOverUI_)
			{
				gameOverUI_->Update();

				// リトライ（ゲームプレイ再開）要求: CRT画面遷移演出を挟む
				if (gameOverUI_->IsRetryRequested())
				{
					if (!CrtTransition::GetInstance()->IsTransitioning())
					{
						input->SetShake(0.0f, 0.0f);
						CrtTransition::GetInstance()->StartTransition("GAMEPLAY", PostProcessRenderer::PostProcessMode::kNormal);
					}
					return;
				}
				// タイトルへ戻る要求: CRT画面遷移演出を挟む
				if (gameOverUI_->IsTitleRequested())
				{
					if (!CrtTransition::GetInstance()->IsTransitioning())
					{
						input->SetShake(0.0f, 0.0f);
						CrtTransition::GetInstance()->StartTransition("TITLE", PostProcessRenderer::PostProcessMode::kGlitch);
					}
					return;
				}
			}
		}

		// ------------------------------------
		// パーティクルの更新（自機崩壊パーティクルの進行・GPU転送）
		// ------------------------------------
		ParticleManager::GetInstance()->Update(camera_->GetViewMatrix(), camera_->GetProjectionMatrix());
	}

	// ------------------------------------
	// UI
	// ------------------------------------

	uiPlayerHp_->SetSize({player_->GetHP() * 4.0f, 40.0f});

	uiPlayerHp_->Update();

	if (homingAmmoUI_ && player_)
	{
		homingAmmoUI_->Update(player_.get());
	}

	// スコアの更新があった場合のみテクスチャを再設定
	if (score_ != prevScore_)
	{
		int temp = score_;
		for (int i = 0; i < kMaxScoreDigits; ++i)
		{
			int digit = temp % 10;
			temp /= 10;
			std::string path = "numbers/" + std::to_string(digit) + ".png";
			uiScoreDigits_[i]->SetTexture(path);
		}
		prevScore_ = score_;
	}

	// スコアスプライトの更新
	for (auto& digitSprite : uiScoreDigits_)
	{
		digitSprite->Update();
	}
}

void GamePlayScene::Draw() {
	// ------------------------------------
	// 背景 (最背面の黒スプライト & サイバー都市)
	// ------------------------------------

	if (backgroundSprite_) {
		backgroundSprite_->Draw();
	}
	if (cityBackground_) {
		cityBackground_->Draw();
	}

	// ------------------------------------
	// オブジェクト
	// ------------------------------------

	level_->Draw();

	// ------------------------------------
	// ゴール
	// ------------------------------------
	if (goal_)
	{
		goal_->Draw();
	}

	// ------------------------------------
	// 敵
	// ------------------------------------

	for (auto& enemy : enemies_)
	{
		enemy->Draw();
	}

	// カウンター跳ね返し弾の描画
	for (auto& counterBullet : counterBullets_)
	{
		counterBullet->Draw();
	}

	// ------------------------------------
	// 衝撃波エフェクト
	// ------------------------------------

	for (auto& shockwave : shockwaves_)
	{
		shockwave->Draw();
	}

	// ------------------------------------
	// 自機
	// ------------------------------------

	player_->Draw();

	// ------------------------------------
	// ロックオン
	// ------------------------------------

	if (phase_ == Phase::kPlay)
	{
		lockOn_->Draw();
	}

	// ------------------------------------
	// パーティクル描画
	// ------------------------------------
	ParticleManager::GetInstance()->Draw();

	// ------------------------------------
	// UI (イントロ演出中、ゲームオーバー中、クリアリザルト中は通常UIを非表示)
	// ------------------------------------

	if (phase_ != Phase::kLeady && phase_ != Phase::kGameOver && phase_ != Phase::kClear)
	{
		uiPlayerHp_->Draw();

		if (homingAmmoUI_)
		{
			homingAmmoUI_->Draw();
		}

		// スコアUIの描画
		for (auto& digitSprite : uiScoreDigits_)
		{
			digitSprite->Draw();
		}
	}

	// ------------------------------------
	// ゲームクリア演出UI（リザルト画面: スコア・撃破数カウントアップ）
	// ------------------------------------
	if (phase_ == Phase::kClear && gameClearUI_ && gameClearUI_->IsActive())
	{
		gameClearUI_->Draw3D();
		gameClearUI_->Draw2D();
	}

	// ------------------------------------
	// ゲームオーバー演出（自機消滅完了後のみ暗幕・GAMEOVER文字・グリッチUIを描画）
	// ------------------------------------
	if (phase_ == Phase::kGameOver && gameOverStep_ == GameOverStep::kGameOverUI && gameOverUI_)
	{
		gameOverUI_->Draw();
	}

	// ------------------------------------
	// フェードアウト (最前面に描画: クリア時など)
	// ------------------------------------
	if (fadeSprite_ && fadeAlpha_ > 0.0f)
	{
		fadeSprite_->Draw();
	}
}


void GamePlayScene::Finalize() {
	backgroundSprite_.reset();
	cityBackground_.reset();
	fadeSprite_.reset();

	if (gameOverUI_)
	{
		gameOverUI_->Reset();
		gameOverUI_.reset();
	}

	gameClearUI_.reset();

	// 画面遷移中（CrtTransition実行中）以外のみ通常描画へ戻す
	if (!CrtTransition::GetInstance()->IsTransitioning())
	{
		PostProcessRenderer::GetInstance()->SetMode(PostProcessRenderer::PostProcessMode::kNormal);
	}
}

void GamePlayScene::CheckAllCollisions() {
	// プレイヤーと敵の衝突判定
	for (auto& enemy : enemies_)
	{
		if (!enemy->IsAlive()) continue; // すでに死亡している敵はスキップ
		if (Collision::CheckCollision(player_.get(), enemy.get()))
		{
			player_->OnCollision();
			enemy->OnCollision();
			if (shake_)
			{
				shake_->Start(0.18f, 0.16f);
			}
		}
	}

	// プレイヤーの弾と敵の衝突判定（跳ね返された赤い弾は敵の攻撃としてプレイヤーへ判定）
	const auto& bullets = player_->GetBullets();
	Vector3 playerPos = player_->GetWorldPosition();
	for (const auto& bullet : bullets)
	{
		if (bullet->IsDead()) continue; // すでに死亡している弾はスキップ

		// ホーミング弾などのカウンター接触直後の反射ターゲット確定
		if (bullet->IsPendingReflect())
		{
			bullet->Reflect(bullet->GetWorldPosition() + Vector3{ 0.0f, 0.0f, -1.7f }, playerPos, 38.0f);
			if (shake_)
			{
				shake_->Start(0.10f, 0.14f);
			}
			continue;
		}

		// 跳ね返されて赤色になった弾は「敵の攻撃」としてプレイヤーと衝突判定を行う
		if (bullet->IsReflected())
		{
			bullet->UpdateReflectTarget(playerPos);
			if (Collision::CheckCollision(player_.get(), bullet))
			{
				bullet->OnCollision();
				player_->OnCollision();
				if (shake_)
				{
					shake_->Start(0.20f, 0.22f);
				}
			}
			continue;
		}

		for (auto& enemy : enemies_)
		{
			if (!enemy->IsAlive()) continue; // すでに死亡している敵はスキップ
			if (Collision::CheckCollision(bullet, enemy.get()))
			{
				if (enemy->IsCountering())
				{
					// カウンター構え中：弾を消さずに赤色の「敵の攻撃」へ変化させてプレイヤーへ跳ね返す
					enemy->OnCounterTriggered(bullet->GetWorldPosition());
					bullet->Reflect(enemy->GetWorldPosition() + Vector3{ 0.0f, 0.0f, -1.7f }, playerPos, 42.0f);
					if (shake_)
					{
						shake_->Start(0.10f, 0.14f);
					}
					break;
				}
				else
				{
					bullet->OnCollision();
					enemy->OnCollision();
					enemy->SetKilledByPlayerBullet(true);
				}
			}
		}
	}

	// プレイヤーとカウンター跳ね返し弾の衝突判定
	for (auto& counterBullet : counterBullets_)
	{
		if (counterBullet->IsDead()) continue;
		if (Collision::CheckCollision(player_.get(), counterBullet.get()))
		{
			counterBullet->OnCollision();
			player_->OnCollision();
			if (shake_)
			{
				shake_->Start(0.20f, 0.22f);
			}
		}
	}
}

void GamePlayScene::ChangePhase(Phase nextPhase) {
	// 次のフェーズをセット
	phase_ = nextPhase;

	switch (phase_)
	{
	case Phase::kLeady:
		introCameraTimer_ = 0.0f;
		playerMaterializeTimer_ = 0.0f;
		if (goal_)
		{
			goal_->Reset();
		}
		if (railCamera_)
		{
			railCamera_->SetIsPlaying(false);
			railCamera_->SetSplineTime(0.0f);
		}
		if (player_)
		{
			player_->SetMaterializeProgress(0.0f);
			player_->SetReticleVisible(false);
		}
		playerMaterializedEffectTriggered_ = false;
		UpdateIntroCamera();
		break;
	case Phase::kPlay:
		if (goal_)
		{
			goal_->Reset();
		}
		if (camera_)
		{
			camera_->SetFovY(introEndFov_);
		}
		if (player_)
		{
			player_->SetMaterializeProgress(1.0f);
			player_->SetReticleVisible(true);
		}
		// レールカメラの再生を開始
		if (railCamera_)
		{
			railCamera_->SetIsPlaying(true);
			railCamera_->SetSplineTime(0.0f);
			if (!useDebugCamera_)
			{
				railCamera_->Update(true);
			}
		}
		break;
	case Phase::kClear:
		isGoalReached_ = true;
		clearStep_ = ClearStep::kHitStop;
		clearStepTimer_ = 0.0f;
		if (player_)
		{
			player_->SetReticleVisible(false);
		}
		// 1. レールカメラの自動進行を停止し、激突時の基準座標と進行方向ベクトルを記録
		if (railCamera_)
		{
			railCamera_->SetIsPlaying(false);
			clearImpactCamPos_ = railCamera_->GetWorldTransform()->translation;
			clearForwardDir_ = railCamera_->GetEndTangent();
		}
		else if (camera_)
		{
			clearImpactCamPos_ = camera_->GetTranslate();
			clearForwardDir_ = { 0.0f, 0.0f, 1.0f };
		}
		// 2. ヴィネットを確実に消去して通常描画に戻す
		PostProcessRenderer::GetInstance()->SetMode(PostProcessRenderer::PostProcessMode::kNormal);
		// 3. ホログラムゲート激突瞬間のヒットストップ演出（ガラス亀裂＆高輝度フラッシュ）を開始！
		{
			Vector3 impactPos = player_ ? player_->GetWorldPosition() : (goal_ ? goal_->GetWorldPosition() : Vector3{ 0.0f, 0.0f, 0.0f });
			if (goal_)
			{
				goal_->StartImpactHitStop(impactPos);
			}
			// 激突瞬間のインパクトスパーク (24個)
			for (int i = 0; i < 24; ++i)
			{
				float angle = (static_cast<float>(i) / 24.0f) * kTwoPi;
				float speed = 3.0f + (static_cast<float>(rand()) / RAND_MAX) * 5.0f;
				Vector3 vel = {
					std::cos(angle) * speed,
					std::sin(angle) * speed,
					-2.0f
				};
				Vector4 col = ((i % 2) == 0)
					? Vector4{ 0.2f, 1.0f, 1.0f, 1.0f }
					: Vector4{ 1.0f, 1.0f, 1.0f, 1.0f };
				ParticleManager::GetInstance()->Emit("CircleParticle", impactPos, vel, col, { 0.20f, 0.20f, 0.20f }, 0.30f, 1);
			}
			if (shake_)
			{
				shake_->Start(0.10f, 0.28f);
			}
		}
		fadeAlpha_ = 0.0f;
		clearWaitTimer_ = 0.0f;
		if (fadeSprite_)
		{
			fadeSprite_->SetColor({0.0f, 0.0f, 0.0f, 0.0f});
			fadeSprite_->Update();
		}
		break;
	case Phase::kGameOver:
		if (player_)
		{
			player_->SetReticleVisible(false);
		}
		// 1. レールカメラの動きを停止
		if (railCamera_)
		{
			railCamera_->SetIsPlaying(false);
		}
		// 2. 自機消滅ステップの初期化（まずは自機が消滅する演出を見届ける）
		gameOverStep_ = GameOverStep::kPlayerDisappearing;
		playerDisappearTimer_ = 0.0f;
		isOuterBreakTriggered_ = false;
		isMiddleBreakTriggered_ = false;
		isCoreBreakTriggered_ = false;
		isPlayerDestroyEffectTriggered_ = false;
		if (gameOverUI_)
		{
			gameOverUI_->Reset();
		}

		// 3. 被弾・機能停止の初期スパーク演出（自機の被弾・火花・ディゾルブ崩壊開始）
		if (!isPlayerDestroyEffectTriggered_ && player_)
		{
			isPlayerDestroyEffectTriggered_ = true;

			// 自機のディゾルブ（消滅演出）を確実に開始
			player_->SetHP(0.0f);
			player_->SetDissolveEnable(true);

			Vector3 playerPos = player_->GetWorldPosition();

			CyberBurstEffectParam burst;
			burst.circleCount = 24;
			burst.circleMinSpeed = 3.5f;
			burst.circleSpeedRange = 4.5f;
			burst.circlePitchRange = 1.6f;
			burst.circleColors = { { 1.0f, 0.25f, 0.30f, 1.0f }, { 0.20f, 0.90f, 1.0f, 1.0f } };
			burst.circleScale = 0.20f;
			burst.circleLife = 0.45f;
			burst.boxCount = 10;
			burst.boxSpeedRange = 5.0f;
			burst.boxColor = { 1.0f, 0.30f, 0.35f, 1.0f };
			burst.boxScale = 0.18f;
			burst.boxLife = 0.35f;
			burst.shakeDuration = 0.15f;
			burst.shakeMagnitude = 0.12f;
			EmitCyberBurstEffect(playerPos, burst);
		}
		// 4. 通常フェードアウトの初期化
		fadeAlpha_ = 0.0f;
		gameOverWaitTimer_ = 0.0f;
		if (fadeSprite_)
		{
			fadeSprite_->SetColor({0.0f, 0.0f, 0.0f, 0.0f});
			fadeSprite_->Update();
		}
		break;
	}
}

void GamePlayScene::UpdateIntroCamera() {
	if (!railCamera_ || !camera_) return;

	float dt = TimeManager::GetInstance()->GetDeltaTime();
	introCameraTimer_ += dt;

	// コースの始点・終点（ゴール）を取得
	const auto& controlPoints = railCamera_->GetControlPoints();
	Vector3 startPos = controlPoints.empty() ? Vector3{ 0.0f, 0.0f, 0.0f } : controlPoints.front();
	Vector3 goalPos = goal_ ? goal_->GetWorldPosition() : (railCamera_ ? railCamera_->CalculateGoalPosition(kPlayerOffsetZ) : Vector3{ 0.0f, 0.0f, 150.0f + kPlayerOffsetZ });
	Vector3 stageCenter = (startPos + goalPos) * 0.5f;

	// 通常プレイ時の初期カメラ座標・回転（スタート位置）
	Vector3 playCamPos = startPos;
	Vector3 playCamRot = { 0.0f, 0.0f, 0.0f };

	// ----------------------------------------------------
	// 1. カメラワーク制御
	// ゴール上空から旋回し、自機背後・通常プレイ視界へスムーズに移動
	// ----------------------------------------------------
	if (introCameraTimer_ < introCameraDuration_) {
		float rawT = (std::min)(1.0f, introCameraTimer_ / (std::max)(0.01f, introCameraDuration_));

		// 緩やかな加減速（Cubic Ease In-Out）
		float t = (rawT < 0.5f)
			? 4.0f * rawT * rawT * rawT
			: 1.0f - std::pow(-2.0f * rawT + 2.0f, 3.0f) / 2.0f;

		// FOV（視野角）の補間: 開始時は広角でステージ全体を捉え、接近とともに通常へ
		float currentFov = introStartFov_ * (1.0f - t) + introEndFov_ * t;
		camera_->SetFovY(currentFov);

		// カメラ座標（3次ベジェ曲線による外側旋回オービット軌道）
		Vector3 p0 = {
			goalPos.x + introStartOffset_.x,
			goalPos.y + introStartOffset_.y,
			goalPos.z + introStartOffset_.z
		};
		Vector3 p1 = {
			stageCenter.x + introSideOffset_.x,
			stageCenter.y + introSideOffset_.y,
			stageCenter.z + introSideOffset_.z
		};
		Vector3 p2 = {
			startPos.x + introApproachOffset_.x,
			startPos.y + introApproachOffset_.y,
			startPos.z + introApproachOffset_.z
		};
		Vector3 p3 = playCamPos;

		// 3次ベジェ補間
		float omt = 1.0f - t;
		Vector3 camPos = p0 * (omt * omt * omt)
			+ p1 * (3.0f * omt * omt * t)
			+ p2 * (3.0f * omt * t * t)
			+ p3 * (t * t * t);

		// 注視点（Look Target）の補間
		Vector3 targetStage = { stageCenter.x, stageCenter.y + 4.0f, stageCenter.z + 10.0f };
		Vector3 targetPlay = { startPos.x, startPos.y, startPos.z + 80.0f };

		// 前半（rawT < 0.35）はステージ中央を注視、0.35〜0.9 でプレイ注視点へスムーズに移行
		float targetT = (std::clamp)((rawT - 0.35f) / 0.55f, 0.0f, 1.0f);
		float targetEase = targetT * targetT * (3.0f - 2.0f * targetT); // Smoothstep
		Vector3 lookTarget = targetStage * (1.0f - targetEase) + targetPlay * targetEase;

		Vector3 toTarget = lookTarget - camPos;
		float distXZ = std::sqrt(toTarget.x * toTarget.x + toTarget.z * toTarget.z);
		float lookPitch = std::atan2(-toTarget.y, (std::max)(0.001f, distXZ));
		float lookYaw = std::atan2(toTarget.x, toTarget.z);

		// 終盤（rawT >= 0.8f）で最終的なプレイ姿勢（正面）へ完全同期
		Vector3 finalRot;
		if (rawT < 0.8f) {
			finalRot = { lookPitch, lookYaw, 0.0f };
		} else {
			float blendRaw = (rawT - 0.8f) / 0.2f;
			float blendT = blendRaw * blendRaw * (3.0f - 2.0f * blendRaw);

			float currentPitch = lookPitch * (1.0f - blendT) + playCamRot.x * blendT;

			float diffYaw = playCamRot.y - lookYaw;
			while (diffYaw < -kPi) diffYaw += kTwoPi;
			while (diffYaw > kPi) diffYaw -= kTwoPi;
			float currentYaw = lookYaw + diffYaw * blendT;

			finalRot = { currentPitch, currentYaw, 0.0f };
		}

		if (!useDebugCamera_) {
			camera_->SetTranslate(camPos);
			camera_->SetRotate(finalRot);
			camera_->CalculateMatrix();
		}
	} else {
		// カメラ移動完了後はスタート地点（通常プレイ視界）に完全固定
		camera_->SetFovY(introEndFov_);
		if (!useDebugCamera_) {
			camera_->SetTranslate(playCamPos);
			camera_->SetRotate(playCamRot);
			camera_->CalculateMatrix();
		}
	}

	// ----------------------------------------------------
	// 2. プレイヤーのマテリアライズ（出現演出）
	// カメラがスタート地点に移動しきる少し前（introCameraDuration_ - playerMaterializeLeadTime_）から生成開始！
	// ----------------------------------------------------
	float spawnStartTime = (std::max)(0.0f, introCameraDuration_ - playerMaterializeLeadTime_);

	if (introCameraTimer_ < spawnStartTime) {
		// まだ生成開始タイミングに達していない場合は完全非表示
		if (player_) {
			player_->SetMaterializeProgress(0.0f);
		}
	} else {
		// カメラが到着しきる少し前から形成進行
		playerMaterializeTimer_ += dt;
		float matProgress = (std::clamp)(playerMaterializeTimer_ / (std::max)(0.01f, playerMaterializeDuration_), 0.0f, 1.0f);

		if (player_) {
			player_->SetMaterializeProgress(matProgress);
			Vector3 playerPos = player_->GetWorldPosition();

			// A. 形成進行中（0.01 < matProgress < 0.98）：
			// 周囲の球面上から中心へ向かって、大量のサイバー光粒子＆グリッチボックスが高速収束！
			if (matProgress > 0.01f && matProgress < 0.98f) {
				// 1フレームあたり 6 個の光粒子ストリーム（渦を巻いて中心へ収束）
				for (int i = 0; i < 6; ++i) {
					float theta = (static_cast<float>(rand()) / RAND_MAX) * kTwoPi;
					float phi = (static_cast<float>(rand()) / RAND_MAX) * 3.1415926f;
					float radius = 1.8f + (static_cast<float>(rand()) / RAND_MAX) * 2.2f;

					Vector3 randOffset = {
						radius * std::sin(phi) * std::cos(theta),
						radius * std::cos(phi),
						radius * std::sin(phi) * std::sin(theta)
					};
					Vector3 pPos = playerPos + randOffset;
					Vector3 tangent = { -randOffset.z * 1.5f, 0.0f, randOffset.x * 1.5f };
					Vector3 pVel = randOffset * -3.2f + tangent;

					int colorType = rand() % 3;
					Vector4 color;
					if (colorType == 0) color = { 0.0f, 1.0f, 1.0f, 0.9f };       // ネオンシアン
					else if (colorType == 1) color = { 1.0f, 0.05f, 0.85f, 0.9f }; // ネオンマゼンタ
					else color = { 1.0f, 0.92f, 0.25f, 0.95f };                   // 超高輝度ゴールド

					ParticleManager::GetInstance()->Emit("CircleParticle", pPos, pVel, color, { 0.16f, 0.16f, 0.16f }, 0.45f, 1);
				}

				// デジタルグリッチボックスの明滅
				if (rand() % 2 == 0) {
					Vector3 randOffset = {
						(static_cast<float>(rand()) / RAND_MAX - 0.5f) * 2.2f,
						(static_cast<float>(rand()) / RAND_MAX - 0.5f) * 2.2f,
						(static_cast<float>(rand()) / RAND_MAX - 0.5f) * 2.2f
					};
					ParticleManager::GetInstance()->Emit("DigitalGlitchBox", playerPos + randOffset, { 0.0f, 0.6f, 0.0f }, { 0.2f, 1.0f, 1.0f, 0.95f }, { 0.18f, 0.18f, 0.18f }, 0.35f, 1);
				}
			}

			// B. 形成完了（matProgress >= 0.98f）の瞬間！
			// 全方位デジタル粒子バースト ＋ カメラシェイク！
			if (matProgress >= kMaterializeCompleteThreshold && !playerMaterializedEffectTriggered_) {
				playerMaterializedEffectTriggered_ = true;

				CyberBurstEffectParam burst;
				burst.circleCount = 36;
				burst.circleMinSpeed = 4.0f;
				burst.circleSpeedRange = 6.0f;
				burst.circlePitchRange = 1.5f;
				burst.circleColors = { { 0.0f, 1.0f, 1.0f, 1.0f }, { 1.0f, 0.2f, 0.9f, 1.0f } };
				burst.circleScale = 0.22f;
				burst.circleLife = 0.55f;
				burst.boxCount = 12;
				burst.boxSpeedRange = 8.0f;
				burst.boxColor = { 1.0f, 0.95f, 0.3f, 1.0f };
				burst.boxScale = 0.22f;
				burst.boxLife = 0.45f;
				burst.shakeDuration = 0.22f;
				burst.shakeMagnitude = 0.40f;
				EmitCyberBurstEffect(playerPos, burst);
			}
		}

		// カメラ移動が完了し、かつ自機形成も完了（＋余韻待機時間）したらプレイフェーズへ移行
		float matPostWait = GlobalVariables::GetInstance()->GetFloatValue("SceneSequence", "PlayerMaterializePostWait", kPlayerMaterializePostWait);
		if (introCameraTimer_ >= introCameraDuration_ &&
			playerMaterializeTimer_ >= playerMaterializeDuration_ + matPostWait) {
			ChangePhase(Phase::kPlay);
		}
	}
}

void GamePlayScene::SpawnEnemyFromSpawner(const LevelData::SpawnerData& spawner) {
	if (spawner.entityType.find("Drone") != std::string::npos ||
		spawner.entityType.find("Formation") != std::string::npos ||
		spawner.entityType.find("Wave") != std::string::npos)
	{
		DroneFlightPattern pattern = DroneFlightPattern::kSineWave;
		if (spawner.entityType.find("Circle") != std::string::npos)
		{
			pattern = DroneFlightPattern::kCircle;
		}
		else if (spawner.entityType.find("Slalom") != std::string::npos)
		{
			pattern = DroneFlightPattern::kSlalom;
		}
		else if (spawner.entityType.find("FigureEight") != std::string::npos)
		{
			pattern = DroneFlightPattern::kFigureEight;
		}

		int droneCount = (std::max)(1, static_cast<int>(GlobalVariables::GetInstance()->GetIntValue("FormationDrone", "DefaultCount", 4)));
		SpawnDroneFormation(spawner.translation, pattern, droneCount);
	}
	else if (spawner.entityType.find("Counter") != std::string::npos)
	{
		auto enemy = std::make_unique<CounterEnemy>();
		enemy->Initialize(enemyModel_.get(), camera_.get(), spawner.translation, player_.get());
		enemy->GetWorldTransform().rotation = spawner.rotation;
		enemy->GetWorldTransform().scale = spawner.scaling;
		enemies_.push_back(std::move(enemy));
	}
	else
	{
		auto enemy = std::make_unique<RusherEnemy>();
		enemy->Initialize(enemyModel_.get(), camera_.get(), spawner.translation, player_.get());
		enemy->GetWorldTransform().rotation = spawner.rotation;
		enemy->GetWorldTransform().scale = spawner.scaling;
		enemies_.push_back(std::move(enemy));
	}
}

void GamePlayScene::EmitCyberBurstEffect(const Vector3& origin, const CyberBurstEffectParam& param) {
	ParticleManager* pm = ParticleManager::GetInstance();
	const Vector4 defaultColor = { 1.0f, 1.0f, 1.0f, 1.0f };

	// 全方位へ光粒子を放出
	for (int i = 0; i < param.circleCount; ++i)
	{
		float angle = (static_cast<float>(i) / static_cast<float>(param.circleCount)) * kTwoPi;
		float speed = param.circleMinSpeed + (static_cast<float>(rand()) / RAND_MAX) * param.circleSpeedRange;
		float pitch = (static_cast<float>(rand()) / RAND_MAX - 0.5f) * param.circlePitchRange;

		Vector3 vel = {
			std::cos(angle) * std::cos(pitch) * speed,
			std::sin(pitch) * speed,
			std::sin(angle) * std::cos(pitch) * speed
		};
		Vector4 color = param.circleColors.empty()
			? defaultColor
			: param.circleColors[static_cast<size_t>(i) % param.circleColors.size()];

		pm->Emit("CircleParticle", origin, vel, color, { param.circleScale, param.circleScale, param.circleScale }, param.circleLife, 1);
	}

	// デジタルグリッチボックスを放出
	for (int i = 0; i < param.boxCount; ++i)
	{
		Vector3 boxVel = {
			(static_cast<float>(rand()) / RAND_MAX - 0.5f) * param.boxSpeedRange,
			(static_cast<float>(rand()) / RAND_MAX - 0.5f) * param.boxSpeedRange,
			(static_cast<float>(rand()) / RAND_MAX - 0.5f) * param.boxSpeedRange
		};
		pm->Emit("DigitalGlitchBox", origin, boxVel, param.boxColor, { param.boxScale, param.boxScale, param.boxScale }, param.boxLife, 1);
	}

	if (shake_ && param.shakeDuration > 0.0f && param.shakeMagnitude > 0.0f)
	{
		shake_->Start(param.shakeDuration, param.shakeMagnitude);
	}
}

void GamePlayScene::SpawnDroneFormation(const Vector3& basePos, DroneFlightPattern pattern, int count) {
	GlobalVariables* gv = GlobalVariables::GetInstance();
	float speedScale = gv->GetFloatValue("FormationDrone", "Speed", 1.0f);
	float ampScale = gv->GetFloatValue("FormationDrone", "WaveAmplitude", kDroneBaseAmp) / kDroneBaseAmp;
	float freqScale = gv->GetFloatValue("FormationDrone", "WaveFrequency", kDroneBaseFreq) / kDroneBaseFreq;
	float lifeTime = gv->GetFloatValue("FormationDrone", "LifeTime", kDroneDefaultLifeTime);

	for (int i = 0; i < count; ++i)
	{
		FormationDroneEnemy::FormationConfig config;
		config.pattern = pattern;
		config.phaseOffset = static_cast<float>(i) * kDronePhaseStep;
		config.lifeTime = lifeTime;

		if (pattern == DroneFlightPattern::kSineWave)
		{
			config.localOffset = { (i - (count - 1) * 0.5f) * kSineWaveSpacingX, 0.0f, static_cast<float>(i) * kSineWaveSpacingZ };
			config.speed = kSineWaveBaseSpeed * speedScale;
			config.waveAmplitude = kSineWaveBaseAmp * ampScale;
			config.waveFrequency = kSineWaveBaseFreq * freqScale;
		}
		else if (pattern == DroneFlightPattern::kCircle)
		{
			config.localOffset = { 0.0f, 0.0f, static_cast<float>(i) * kCircleSpacingZ };
			config.speed = kCircleBaseSpeed * speedScale;
			config.waveAmplitude = kCircleBaseAmp * ampScale;
			config.waveFrequency = kCircleBaseFreq * freqScale;
		}
		else if (pattern == DroneFlightPattern::kSlalom)
		{
			config.localOffset = { 0.0f, (i - (count - 1) * 0.5f) * kSlalomSpacingY, static_cast<float>(i) * kSlalomSpacingZ };
			config.speed = kSlalomBaseSpeed * speedScale;
			config.waveAmplitude = kSlalomBaseAmp * ampScale;
			config.waveFrequency = kSlalomBaseFreq * freqScale;
		}
		else if (pattern == DroneFlightPattern::kFigureEight)
		{
			config.localOffset = { 0.0f, 0.0f, static_cast<float>(i) * kFigureEightSpacingZ };
			config.speed = kFigureEightBaseSpeed * speedScale;
			config.waveAmplitude = kFigureEightBaseAmp * ampScale;
			config.waveFrequency = kFigureEightBaseFreq * freqScale;
		}

		auto drone = std::make_unique<FormationDroneEnemy>();
		drone->Initialize(enemyModel_.get(), camera_.get(), basePos, config);
		enemies_.push_back(std::move(drone));
	}
}

void GamePlayScene::UpdateImGui() {
#ifdef USE_IMGUI
	ImGui::Begin("デバッグウィンドウ");

	// FPSを表示
	ImGui::Text("FPS: %.1f", ImGui::GetIO().Framerate);
	ImGui::Text("Score: %d", score_);
	ImGui::Text("Active Enemies: %d", static_cast<int>(enemies_.size()));

	const char* phaseStr = "Unknown";
	switch (phase_) {
	case Phase::kLeady: phaseStr = "Ready"; break;
	case Phase::kPlay: phaseStr = "Play"; break;
	case Phase::kClear: phaseStr = "Clear"; break;
	case Phase::kGameOver: phaseStr = "GameOver"; break;
	}
	ImGui::Text("Phase: %s", phaseStr);
	ImGui::Text("Fade Alpha: %.2f", fadeAlpha_);
	if (phase_ == Phase::kPlay) {
		if (ImGui::Button("Debug: Warp Near Goal (Test Gate Appear)")) {
			if (railCamera_ && !railCamera_->GetIsLoop())
			{
				float maxTime = static_cast<float>((std::max) (0ULL, railCamera_->GetControlPoints().size()) - 1);
				railCamera_->SetSplineTime(maxTime * 0.65f);
				railCamera_->Update(!useDebugCamera_);
			}
		}
		ImGui::SameLine();
		if (ImGui::Button("Debug: Trigger Goal (Clear)")) {
			if (railCamera_ && !railCamera_->GetIsLoop())
			{
				float maxTime = static_cast<float>((std::max) (0ULL, railCamera_->GetControlPoints().size()) - 1);
				railCamera_->SetSplineTime(maxTime);
				railCamera_->Update(!useDebugCamera_);
			}
			if (player_)
			{
				player_->UpdateAnimationOnly();
			}
			ChangePhase(Phase::kClear);
		}
	}

	if (ImGui::CollapsingHeader("Stage Intro Camera", ImGuiTreeNodeFlags_DefaultOpen))
	{
		ImGui::SliderFloat("Camera Move Duration (s)", &introCameraDuration_, 1.0f, 10.0f, "%.1f");
		ImGui::SliderFloat("Player Spawn Lead Time (s)", &playerMaterializeLeadTime_, 0.0f, 3.0f, "%.2f");
		ImGui::SliderFloat("Player Materialize Duration (s)", &playerMaterializeDuration_, 0.5f, 5.0f, "%.1f");
		ImGui::SliderFloat("Start FOV", &introStartFov_, 0.3f, 1.2f, "%.2f rad");
		ImGui::DragFloat3("p0: Start (Goal Offset)", &introStartOffset_.x, 0.5f, -200.0f, 200.0f);
		ImGui::DragFloat3("p1: Side (Mid Offset)", &introSideOffset_.x, 0.5f, -200.0f, 200.0f);
		ImGui::DragFloat3("p2: Approach (Start Offset)", &introApproachOffset_.x, 0.5f, -200.0f, 200.0f);

		if (ImGui::Button("Replay Intro Camera"))
		{
			ChangePhase(Phase::kLeady);
		}
	}

	if (ImGui::CollapsingHeader("City Background", ImGuiTreeNodeFlags_DefaultOpen))
	{
		if (cityBackground_)
		{
			float baseY = cityBackground_->GetBaseY();
			if (ImGui::SliderFloat("Base Y (Height)", &baseY, -50.0f, 10.0f, "%.1f"))
			{
				cityBackground_->SetBaseY(baseY);
			}

			float fogNear = cityBackground_->GetFogNear();
			float fogFar = cityBackground_->GetFogFar();
			bool fogChanged = false;
			if (ImGui::SliderFloat("Depth Fade Near (Start)", &fogNear, 10.0f, 300.0f, "%.1f m")) {
				fogChanged = true;
			}
			if (ImGui::SliderFloat("Depth Fade Far (End)", &fogFar, 50.0f, 600.0f, "%.1f m")) {
				fogChanged = true;
			}
			if (fogChanged) {
				cityBackground_->SetFog(fogNear, fogFar);
				if (goal_) {
					goal_->SetFog(fogNear, fogFar);
				}
			}

			if (camera_) {
				float farClip = camera_->GetFarClip();
				if (ImGui::SliderFloat("Camera Far Clip", &farClip, 100.0f, 1000.0f, "%.0f m")) {
					camera_->SetFarClip(farClip);
					if (debugCamera_) {
						debugCamera_->SetFarClip(farClip);
					}
				}
			}
		}
	}

	if (ImGui::CollapsingHeader("Enemy Spawner Debug"))
	{
		Vector3 spawnFront = { 0.0f, 0.0f, 60.0f };
		if (player_)
		{
			spawnFront = player_->GetWorldTransform()->GetWorldPosition() + Vector3{ 0.0f, 0.0f, 80.0f };
		}

		if (ImGui::Button("Spawn Wave Formation (4)"))
		{
			SpawnDroneFormation(spawnFront, DroneFlightPattern::kSineWave, 4);
		}
		ImGui::SameLine();
		if (ImGui::Button("Spawn Circle Formation (4)"))
		{
			SpawnDroneFormation(spawnFront, DroneFlightPattern::kCircle, 4);
		}
		if (ImGui::Button("Spawn Slalom Formation (4)"))
		{
			SpawnDroneFormation(spawnFront, DroneFlightPattern::kSlalom, 4);
		}
		ImGui::SameLine();
		if (ImGui::Button("Spawn 8-Shape Formation (4)"))
		{
			SpawnDroneFormation(spawnFront, DroneFlightPattern::kFigureEight, 4);
		}
		if (ImGui::Button("Spawn Counter Enemy"))
		{
			Vector3 counterPos = player_
				? (player_->GetWorldTransform()->GetWorldPosition() + Vector3{ 0.0f, 0.0f, 35.0f })
				: Vector3{ 0.0f, 0.0f, 35.0f };
			auto counter = std::make_unique<CounterEnemy>();
			counter->Initialize(enemyModel_.get(), camera_.get(), counterPos, player_.get());
			enemies_.push_back(std::move(counter));
		}
		ImGui::SameLine();
		if (ImGui::Button("Spawn Rusher Enemy"))
		{
			Vector3 rusherPos = player_
				? (player_->GetWorldTransform()->GetWorldPosition() + Vector3{ 0.0f, 0.0f, 35.0f })
				: Vector3{ 0.0f, 0.0f, 35.0f };
			auto rusher = std::make_unique<RusherEnemy>();
			rusher->Initialize(enemyModel_.get(), camera_.get(), rusherPos, player_.get());
			enemies_.push_back(std::move(rusher));
		}
	}

	if (ImGui::CollapsingHeader("Player Reticle (Cyberpunk HUD)", ImGuiTreeNodeFlags_DefaultOpen))
	{
		if (player_ && player_->GetReticle())
		{
			Reticle* reticle = player_->GetReticle();
			int themeIdx = static_cast<int>(reticle->GetColorTheme());
			const char* themeItems[] = {
				"1. Cyber Amber & Solar White (最高視認性・対比色オレンジ/琥珀&白)",
				"2. Electric Lime & Citron (超蛍光ライムグリーン&イエロー)",
				"3. Neon Gold & Cyber Magenta (ゴールド&マゼンタ華麗ツートン)",
				"4. Solar Crimson & White (プラズマクリムゾン戦闘機HUD)"
			};
			if (ImGui::Combo("HUD Color Theme", &themeIdx, themeItems, IM_ARRAYSIZE(themeItems)))
			{
				reticle->SetColorTheme(static_cast<Reticle::ColorTheme>(themeIdx));
			}
		}
	}

	if (ImGui::CollapsingHeader("Homing Bullet (Recharge System)", ImGuiTreeNodeFlags_DefaultOpen))
	{
		if (player_)
		{
			ImGui::Text("Ammo: %d / %d", player_->GetHomingAmmo(), player_->GetMaxHomingAmmo());
			float progress = player_->GetHomingRechargeProgress();
			char buf[32];
			if (player_->GetHomingAmmo() >= player_->GetMaxHomingAmmo()) {
				snprintf(buf, sizeof(buf), "FULL STOCK");
			} else {
				snprintf(buf, sizeof(buf), "Recharging %.0f%%", progress * 100.0f);
			}
			ImGui::ProgressBar(progress, ImVec2(0.0f, 0.0f), buf);

			float rechargeTime = player_->GetHomingRechargeTime();
			if (ImGui::SliderFloat("Recharge Time per Bullet (s)", &rechargeTime, 0.3f, 5.0f, "%.1f s"))
			{
				player_->SetHomingRechargeTime(rechargeTime);
			}

			if (homingAmmoUI_)
			{
				Vector2 uiPos = homingAmmoUI_->GetPosition();
				if (ImGui::DragFloat2("Ammo UI Pos", &uiPos.x, 1.0f, 0.0f, 1920.0f))
				{
					homingAmmoUI_->SetPosition(uiPos);
					GlobalVariables::GetInstance()->SetValue("GamePlayUI", "HomingAmmoUIPos", uiPos);
				}
			}
		}
	}

	// CRT画面遷移デバッグ
	CrtTransition::GetInstance()->UpdateImGui();

	ImGui::End();
#endif
}

void GamePlayScene::RegisterGlobalVariables() {
	GlobalVariables* gv = GlobalVariables::GetInstance();

	// ステージ設定
	gv->CreateGroup("StageConfig");
	gv->AddItem("StageConfig", "LevelName", std::string("stage1"));
	gv->AddItem("StageConfig", "CameraFarClip", 600.0f);
	gv->AddItem("StageConfig", "RailSpeed", 0.32f);
	gv->AddItem("StageConfig", "PlayerOffsetZ", kPlayerOffsetZ);
	gv->AddItem("StageConfig", "GoalAppearDistance", kGoalAppearDistance);
	gv->AddItem("StageConfig", "CityRoadHalfWidth", 20.0f);
	gv->AddItem("StageConfig", "CityBuildingInterval", 8.0f);
	gv->AddItem("StageConfig", "CityExtraEndMargin", 150.0f);
	gv->AddItem("StageConfig", "CityFogNear", 80.0f);
	gv->AddItem("StageConfig", "CityFogFar", 300.0f);
	gv->AddItem("StageConfig", "DirLightColor", Vector4{ 1.0f, 1.0f, 1.0f, 1.0f });
	gv->AddItem("StageConfig", "DirLightDirection", Vector3{ 0.0f, -1.0f, 0.5f });
	gv->AddItem("StageConfig", "DirLightIntensity", 1.0f);

	// 演出シーケンス設定
	gv->CreateGroup("SceneSequence");
	gv->AddItem("SceneSequence", "IntroCameraDuration", introCameraDuration_);
	gv->AddItem("SceneSequence", "PlayerMaterializeLeadTime", playerMaterializeLeadTime_);
	gv->AddItem("SceneSequence", "PlayerMaterializeDuration", playerMaterializeDuration_);
	gv->AddItem("SceneSequence", "PlayerMaterializePostWait", kPlayerMaterializePostWait);
	gv->AddItem("SceneSequence", "IntroStartOffset", introStartOffset_);
	gv->AddItem("SceneSequence", "IntroSideOffset", introSideOffset_);
	gv->AddItem("SceneSequence", "IntroApproachOffset", introApproachOffset_);
	gv->AddItem("SceneSequence", "IntroStartFov", introStartFov_);
	gv->AddItem("SceneSequence", "IntroEndFov", introEndFov_);
	gv->AddItem("SceneSequence", "ClearHitStopDuration", kClearHitStopDuration);
	gv->AddItem("SceneSequence", "ClearShatterDuration", kClearShatterDuration);
	gv->AddItem("SceneSequence", "PlayerDisappearPostWait", kPlayerDisappearPostWait);
	gv->AddItem("SceneSequence", "KillShakeDuration", 0.15f);
	gv->AddItem("SceneSequence", "KillShakeMagnitude", 0.35f);
	gv->AddItem("SceneSequence", "ReflectShakeDuration", 0.10f);
	gv->AddItem("SceneSequence", "ReflectShakeMagnitude", 0.14f);

	// UI配置・サイズ設定
	gv->CreateGroup("GamePlayUI");
	gv->AddItem("GamePlayUI", "HpBarPos", Vector2{ 10.0f, 10.0f });
	gv->AddItem("GamePlayUI", "HpBarHeight", 40.0f);
	gv->AddItem("GamePlayUI", "HpBarWidthPerHp", 4.0f);
	gv->AddItem("GamePlayUI", "HomingAmmoUIPos", Vector2{ 12.0f, 58.0f });
	gv->AddItem("GamePlayUI", "ScoreStartPos", Vector2{ 1260.0f, 20.0f });
	gv->AddItem("GamePlayUI", "ScoreDigitSize", Vector2{ 24.0f, 48.0f });
}

void GamePlayScene::ApplyGlobalVariables() {
	GlobalVariables* gv = GlobalVariables::GetInstance();

	// 演出シーケンスパラメータ同期
	introCameraDuration_ = (std::max)(0.1f, gv->GetFloatValue("SceneSequence", "IntroCameraDuration", 3.8f));
	playerMaterializeLeadTime_ = gv->GetFloatValue("SceneSequence", "PlayerMaterializeLeadTime", 1.2f);
	playerMaterializeDuration_ = (std::max)(0.1f, gv->GetFloatValue("SceneSequence", "PlayerMaterializeDuration", 1.4f));
	introStartOffset_ = gv->GetVector3Value("SceneSequence", "IntroStartOffset", { 65.0f, 55.0f, 45.0f });
	introSideOffset_ = gv->GetVector3Value("SceneSequence", "IntroSideOffset", { 80.0f, 40.0f, 20.0f });
	introApproachOffset_ = gv->GetVector3Value("SceneSequence", "IntroApproachOffset", { 35.0f, 15.0f, -25.0f });
	introStartFov_ = gv->GetFloatValue("SceneSequence", "IntroStartFov", 0.65f);
	introEndFov_ = gv->GetFloatValue("SceneSequence", "IntroEndFov", 0.45f);

	// レールカメラ速度同期
	if (railCamera_) {
		railCamera_->SetSpeed(gv->GetFloatValue("StageConfig", "RailSpeed", 0.32f));
	}

	// ライト同期
	LightManager* lightManager = LightManager::GetInstance();
	lightManager->SetDirectionalLightColor(gv->GetVector4Value("StageConfig", "DirLightColor", { 1.0f, 1.0f, 1.0f, 1.0f }));
	lightManager->SetDirectionalLightDirection(gv->GetVector3Value("StageConfig", "DirLightDirection", { 0.0f, -1.0f, 0.5f }));
	lightManager->SetDirectionalLightIntensity(gv->GetFloatValue("StageConfig", "DirLightIntensity", 1.0f));

	// フォグ同期
	if (cityBackground_) {
		float fogNear = gv->GetFloatValue("StageConfig", "CityFogNear", 80.0f);
		float fogFar = gv->GetFloatValue("StageConfig", "CityFogFar", 300.0f);
		cityBackground_->SetFog(fogNear, fogFar);
		if (goal_) {
			goal_->SetFog(fogNear, fogFar);
		}
	}

	// UI位置・サイズ同期
	if (uiPlayerHp_ && player_) {
		uiPlayerHp_->SetPosition(gv->GetVector2Value("GamePlayUI", "HpBarPos", { 10.0f, 10.0f }));
		float hpBarHeight = gv->GetFloatValue("GamePlayUI", "HpBarHeight", 40.0f);
		float hpBarWidthPerHp = gv->GetFloatValue("GamePlayUI", "HpBarWidthPerHp", 4.0f);
		uiPlayerHp_->SetSize({ player_->GetHP() * hpBarWidthPerHp, hpBarHeight });
	}
	if (homingAmmoUI_) {
		homingAmmoUI_->SetPosition(gv->GetVector2Value("GamePlayUI", "HomingAmmoUIPos", { 12.0f, 58.0f }));
	}
}
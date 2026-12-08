#include "PlayerHpUI.h"
#include "HomingAmmoUI.h"
#include "Sprite.h"
#include "Player.h"
#include "TimeManager.h"
#include <algorithm>
#include <cmath>
#include <string>

using namespace MyEngine;

namespace {
	constexpr float kPanelWidth = 290.0f;
	constexpr float kPanelHeight = 44.0f;

	constexpr float kDividerOffsetX = 66.0f;

	constexpr float kBarOffsetX = 74.0f;
	constexpr float kBarOffsetY = 18.0f;
	constexpr float kBarTrackW = 207.0f;
	constexpr float kBarTrackH = 18.0f;
	constexpr float kBarInnerW = 205.0f;
	constexpr float kBarInnerH = 14.0f;
	constexpr float kBarTipW = 2.0f;

	constexpr float kDamageFlashDuration = 0.25f;
	constexpr float kTrailHoldDuration = 0.22f;
	constexpr float kTrailDrainSpeed = 0.65f;
}

PlayerHpUI::PlayerHpUI() = default;
PlayerHpUI::~PlayerHpUI() = default;

void PlayerHpUI::Initialize(const Vector2& basePos) {
	basePos_ = basePos;
	isVisible_ = true;
	displayedHpRatio_ = 1.0f;
	prevHpRatio_ = 1.0f;
	damageFlashTimer_ = 0.0f;
	trailHoldTimer_ = 0.0f;
	pulseTimer_ = 0.0f;
	isCritical_ = false;
	isInitializedHp_ = false;
	for (int i = 0; i < kHpDigits; ++i) {
		prevDisplayedDigits_[i] = -1;
	}

	// ------------------------------------------------------------
	// パネル外枠・背景（HomingAmmoUIと完全統一）
	// ------------------------------------------------------------
	bgSprite_ = std::make_unique<Sprite>();
	bgSprite_->Initialize("white.png", basePos_, { 0.0f, 0.0f });
	bgSprite_->SetSize({ kPanelWidth, kPanelHeight });
	bgSprite_->SetColor({ 0.03f, 0.07f, 0.12f, 0.82f });

	leftAccentSprite_ = std::make_unique<Sprite>();
	leftAccentSprite_->Initialize("white.png", basePos_, { 0.0f, 0.0f });
	leftAccentSprite_->SetSize({ 3.0f, kPanelHeight });
	leftAccentSprite_->SetColor({ 0.0f, 0.92f, 1.0f, 0.95f });

	topBorderSprite_ = std::make_unique<Sprite>();
	topBorderSprite_->Initialize("white.png", basePos_, { 0.0f, 0.0f });
	topBorderSprite_->SetSize({ kPanelWidth, 1.0f });
	topBorderSprite_->SetColor({ 0.2f, 0.7f, 0.9f, 0.45f });

	bottomBorderSprite_ = std::make_unique<Sprite>();
	bottomBorderSprite_->Initialize("white.png", { basePos_.x, basePos_.y + kPanelHeight - 1.0f }, { 0.0f, 0.0f });
	bottomBorderSprite_->SetSize({ kPanelWidth, 1.0f });
	bottomBorderSprite_->SetColor({ 0.2f, 0.7f, 0.9f, 0.30f });

	rightCornerTopSprite_ = std::make_unique<Sprite>();
	rightCornerTopSprite_->Initialize("white.png", { basePos_.x + kPanelWidth - 2.0f, basePos_.y }, { 0.0f, 0.0f });
	rightCornerTopSprite_->SetSize({ 2.0f, 10.0f });
	rightCornerTopSprite_->SetColor({ 0.0f, 0.92f, 1.0f, 0.75f });

	rightCornerBottomSprite_ = std::make_unique<Sprite>();
	rightCornerBottomSprite_->Initialize("white.png", { basePos_.x + kPanelWidth - 2.0f, basePos_.y + kPanelHeight - 10.0f }, { 0.0f, 0.0f });
	rightCornerBottomSprite_->SetSize({ 2.0f, 10.0f });
	rightCornerBottomSprite_->SetColor({ 0.0f, 0.92f, 1.0f, 0.75f });

	dividerSprite_ = std::make_unique<Sprite>();
	dividerSprite_->Initialize("white.png", { basePos_.x + kDividerOffsetX, basePos_.y + 6.0f }, { 0.0f, 0.0f });
	dividerSprite_->SetSize({ 1.0f, 32.0f });
	dividerSprite_->SetColor({ 0.25f, 0.45f, 0.55f, 0.50f });

	// ------------------------------------------------------------
	// 左セクション：3桁デジタルHP表示
	// ------------------------------------------------------------
	hpDigitSprites_.resize(kHpDigits);
	for (int i = 0; i < kHpDigits; ++i) {
		hpDigitSprites_[i] = std::make_unique<Sprite>();
		hpDigitSprites_[i]->Initialize("numbers/0.png", { basePos_.x + 11.0f + static_cast<float>(i) * 16.0f, basePos_.y + 9.0f }, { 0.0f, 0.0f });
		hpDigitSprites_[i]->SetSize({ 15.0f, 26.0f });
		hpDigitSprites_[i]->SetColor({ 0.2f, 0.95f, 1.0f, 1.0f });
	}

	// ------------------------------------------------------------
	// 右セクション：大きめHPラベル & 警告表示 & 単体連続HPバー
	// ------------------------------------------------------------
	hpHeaderText_ = std::make_unique<PixelText>();
	hpHeaderText_->Initialize("HP", { basePos_.x + kBarOffsetX, basePos_.y + 4.0f }, 0.90f);
	hpHeaderText_->SetColor({ 0.2f, 0.95f, 1.0f, 0.95f });

	statusCritText_ = std::make_unique<PixelText>();
	statusCritText_->Initialize("CRITICAL", { basePos_.x + kBarOffsetX + 28.0f, basePos_.y + 6.0f }, 0.62f);
	statusCritText_->SetColor({ 1.0f, 0.22f, 0.30f, 1.0f });
	statusCritText_->SetVisible(false);

	statusIndicatorSprite_ = std::make_unique<Sprite>();
	statusIndicatorSprite_->Initialize("white.png", { basePos_.x + 271.0f, basePos_.y + 7.0f }, { 0.0f, 0.0f });
	statusIndicatorSprite_->SetSize({ 10.0f, 4.0f });
	statusIndicatorSprite_->SetColor({ 0.1f, 0.95f, 1.0f, 0.95f });

	const float barX = basePos_.x + kBarOffsetX;
	const float barY = basePos_.y + kBarOffsetY;

	barBgSprite_ = std::make_unique<Sprite>();
	barBgSprite_->Initialize("white.png", { barX, barY }, { 0.0f, 0.0f });
	barBgSprite_->SetSize({ kBarTrackW, kBarTrackH });
	barBgSprite_->SetColor({ 0.06f, 0.13f, 0.19f, 0.85f });

	barTopBorderSprite_ = std::make_unique<Sprite>();
	barTopBorderSprite_->Initialize("white.png", { barX, barY }, { 0.0f, 0.0f });
	barTopBorderSprite_->SetSize({ kBarTrackW, 1.0f });
	barTopBorderSprite_->SetColor({ 0.2f, 0.7f, 0.9f, 0.45f });

	barBottomBorderSprite_ = std::make_unique<Sprite>();
	barBottomBorderSprite_->Initialize("white.png", { barX, barY + kBarTrackH - 1.0f }, { 0.0f, 0.0f });
	barBottomBorderSprite_->SetSize({ kBarTrackW, 1.0f });
	barBottomBorderSprite_->SetColor({ 0.2f, 0.7f, 0.9f, 0.45f });

	barTrailSprite_ = std::make_unique<Sprite>();
	barTrailSprite_->Initialize("white.png", { barX + 1.0f, barY + 2.0f }, { 0.0f, 0.0f });
	barTrailSprite_->SetSize({ kBarInnerW, kBarInnerH });
	barTrailSprite_->SetColor({ 1.0f, 0.25f, 0.45f, 0.85f });

	barFillSprite_ = std::make_unique<Sprite>();
	barFillSprite_->Initialize("white.png", { barX + 1.0f, barY + 2.0f }, { 0.0f, 0.0f });
	barFillSprite_->SetSize({ kBarInnerW, kBarInnerH });
	barFillSprite_->SetColor({ 0.1f, 0.95f, 1.0f, 0.95f });

	barGlowSprite_ = std::make_unique<Sprite>();
	barGlowSprite_->Initialize("white.png", { barX + 1.0f, barY + 2.0f }, { 0.0f, 0.0f });
	barGlowSprite_->SetSize({ kBarInnerW, 2.0f });
	barGlowSprite_->SetColor({ 0.75f, 1.0f, 1.0f, 0.95f });

	barTipSprite_ = std::make_unique<Sprite>();
	barTipSprite_->Initialize("white.png", { barX + 1.0f + kBarInnerW - kBarTipW, barY + 2.0f }, { 0.0f, 0.0f });
	barTipSprite_->SetSize({ kBarTipW, kBarInnerH });
	barTipSprite_->SetColor({ 1.0f, 1.0f, 1.0f, 0.95f });

	// バー下部の微小目盛り（25% / 50% / 75%）
	scaleTickSprites_.resize(kScaleTickCount);
	for (int i = 0; i < kScaleTickCount; ++i) {
		const float ratio = static_cast<float>(i + 1) / static_cast<float>(kScaleTickCount + 1);
		scaleTickSprites_[i] = std::make_unique<Sprite>();
		scaleTickSprites_[i]->Initialize("white.png", { barX + kBarTrackW * ratio, barY + kBarTrackH + 1.0f }, { 0.0f, 0.0f });
		scaleTickSprites_[i]->SetSize({ 1.0f, 3.0f });
		scaleTickSprites_[i]->SetColor({ 0.25f, 0.65f, 0.80f, 0.55f });
	}

	ApplyPositions();
}

void PlayerHpUI::SetPosition(const Vector2& pos) {
	basePos_ = pos;
	ApplyPositions();
}

void PlayerHpUI::ApplyPositions() {
	if (!bgSprite_) return;

	bgSprite_->SetPosition(basePos_);
	leftAccentSprite_->SetPosition(basePos_);
	topBorderSprite_->SetPosition(basePos_);
	bottomBorderSprite_->SetPosition({ basePos_.x, basePos_.y + kPanelHeight - 1.0f });
	rightCornerTopSprite_->SetPosition({ basePos_.x + kPanelWidth - 2.0f, basePos_.y });
	rightCornerBottomSprite_->SetPosition({ basePos_.x + kPanelWidth - 2.0f, basePos_.y + kPanelHeight - 10.0f });
	dividerSprite_->SetPosition({ basePos_.x + kDividerOffsetX, basePos_.y + 6.0f });

	for (int i = 0; i < kHpDigits; ++i) {
		hpDigitSprites_[i]->SetPosition({ basePos_.x + 11.0f + static_cast<float>(i) * 16.0f, basePos_.y + 9.0f });
	}

	hpHeaderText_->SetPosition({ basePos_.x + kBarOffsetX, basePos_.y + 4.0f });
	statusCritText_->SetPosition({ basePos_.x + kBarOffsetX + 28.0f, basePos_.y + 6.0f });
	statusIndicatorSprite_->SetPosition({ basePos_.x + 271.0f, basePos_.y + 7.0f });

	const float barX = basePos_.x + kBarOffsetX;
	const float barY = basePos_.y + kBarOffsetY;
	barBgSprite_->SetPosition({ barX, barY });
	barTopBorderSprite_->SetPosition({ barX, barY });
	barBottomBorderSprite_->SetPosition({ barX, barY + kBarTrackH - 1.0f });
	barTrailSprite_->SetPosition({ barX + 1.0f, barY + 2.0f });
	barFillSprite_->SetPosition({ barX + 1.0f, barY + 2.0f });
	barGlowSprite_->SetPosition({ barX + 1.0f, barY + 2.0f });

	for (int i = 0; i < kScaleTickCount; ++i) {
		const float ratio = static_cast<float>(i + 1) / static_cast<float>(kScaleTickCount + 1);
		scaleTickSprites_[i]->SetPosition({ barX + kBarTrackW * ratio, barY + kBarTrackH + 1.0f });
	}
}

void PlayerHpUI::Update(const Player* player) {
	if (!player) return;

	float dt = TimeManager::GetInstance()->GetDeltaTime();
	dt = std::clamp(dt, 0.0f, 0.05f);
	pulseTimer_ += dt;

	const float maxHp = (std::max)(1.0f, player->GetMaxHP());
	const float hp = std::clamp(player->GetHP(), 0.0f, maxHp);
	const float hpRatio = std::clamp(hp / maxHp, 0.0f, 1.0f);

	// 初回同期
	if (!isInitializedHp_) {
		isInitializedHp_ = true;
		prevHpRatio_ = hpRatio;
		displayedHpRatio_ = hpRatio;
	}

	// 被弾検知（フラッシュ & ダメージ追従バー遅延開始）
	if (hpRatio < prevHpRatio_ - 0.001f) {
		damageFlashTimer_ = kDamageFlashDuration;
		trailHoldTimer_ = kTrailHoldDuration;
	} else if (hpRatio > prevHpRatio_ + 0.001f) {
		displayedHpRatio_ = (std::max)(displayedHpRatio_, hpRatio);
	}
	prevHpRatio_ = hpRatio;

	// ダメージ追従バーの滑らかな減少
	if (displayedHpRatio_ > hpRatio) {
		if (trailHoldTimer_ > 0.0f) {
			trailHoldTimer_ -= dt;
		} else {
			displayedHpRatio_ = (std::max)(hpRatio, displayedHpRatio_ - kTrailDrainSpeed * dt);
		}
	} else {
		displayedHpRatio_ = hpRatio;
	}

	// 被弾フラッシュ減衰
	if (damageFlashTimer_ > 0.0f) {
		damageFlashTimer_ = (std::max)(0.0f, damageFlashTimer_ - dt);
	}
	const float flashT = damageFlashTimer_ / kDamageFlashDuration;

	// HP残量に応じたカラーテーマ決定
	isCritical_ = (hpRatio <= 0.25f);
	const bool isCaution = (!isCritical_ && hpRatio <= 0.50f);

	const float critPulse = 0.55f + 0.45f * std::sin(pulseTimer_ * 14.0f);
	const float normalPulse = 0.85f + 0.15f * std::sin(pulseTimer_ * 4.5f);

	Vector4 mainColor;
	Vector4 glowColor;
	Vector4 borderColor;
	Vector4 bgColor;

	if (isCritical_) {
		mainColor = { 1.0f, 0.18f, 0.28f, 0.95f * critPulse + 0.05f };
		glowColor = { 1.0f, 0.65f, 0.70f, 0.95f * critPulse };
		borderColor = { 1.0f, 0.22f, 0.30f, 0.55f + 0.40f * critPulse };
		bgColor = { 0.14f * critPulse + 0.04f, 0.03f, 0.06f, 0.86f };
	} else if (isCaution) {
		mainColor = { 1.0f, 0.78f, 0.15f, 0.95f };
		glowColor = { 1.0f, 0.96f, 0.65f, 0.95f };
		borderColor = { 1.0f, 0.75f, 0.20f, 0.55f };
		bgColor = { 0.05f, 0.07f, 0.10f, 0.84f };
	} else {
		mainColor = { 0.10f, 0.95f, 1.0f, 0.95f };
		glowColor = { 0.72f, 1.0f, 1.0f, 0.95f };
		borderColor = { 0.20f, 0.75f, 0.95f, 0.48f };
		bgColor = { 0.03f, 0.07f, 0.12f, 0.82f };
	}

	// 被弾時フラッシュ合成
	if (flashT > 0.0f) {
		bgColor.x = (std::min)(1.0f, bgColor.x + 0.45f * flashT);
		bgColor.y = (std::min)(1.0f, bgColor.y + 0.10f * flashT);
		bgColor.z = (std::min)(1.0f, bgColor.z + 0.14f * flashT);
		borderColor = { 1.0f, 0.45f + 0.55f * flashT, 0.50f + 0.50f * flashT, 1.0f };
	}

	// パネル装飾カラー適用
	bgSprite_->SetColor(bgColor);
	leftAccentSprite_->SetColor({ mainColor.x, mainColor.y, mainColor.z, 0.95f });
	topBorderSprite_->SetColor(borderColor);
	bottomBorderSprite_->SetColor({ borderColor.x, borderColor.y, borderColor.z, borderColor.w * 0.7f });
	rightCornerTopSprite_->SetColor({ mainColor.x, mainColor.y, mainColor.z, 0.80f });
	rightCornerBottomSprite_->SetColor({ mainColor.x, mainColor.y, mainColor.z, 0.80f });

	hpHeaderText_->SetColor({ mainColor.x, mainColor.y, mainColor.z, 0.95f });

	// 危険時警告表示（HPは常に表示し、危険時は隣にCRITICALを点滅表示）
	if (isCritical_) {
		statusCritText_->SetVisible(true);
		statusCritText_->SetColor({ 1.0f, 0.25f, 0.32f, critPulse });
		statusIndicatorSprite_->SetColor({ 1.0f, 0.18f, 0.28f, critPulse });
	} else {
		statusCritText_->SetVisible(false);
		statusIndicatorSprite_->SetColor({ mainColor.x, mainColor.y, mainColor.z, normalPulse });
	}

	// 3桁デジタルHP更新
	const int hpInt = std::clamp(static_cast<int>(std::ceil(hp)), 0, 999);
	const int digits[kHpDigits] = {
		(hpInt / 100) % 10,
		(hpInt / 10) % 10,
		hpInt % 10
	};
	for (int i = 0; i < kHpDigits; ++i) {
		if (digits[i] != prevDisplayedDigits_[i]) {
			hpDigitSprites_[i]->SetTexture("numbers/" + std::to_string(digits[i]) + ".png");
			prevDisplayedDigits_[i] = digits[i];
		}
		const bool isLeadingZero = (i == 0 && hpInt < 100) || (i == 1 && hpInt < 10);
		if (isLeadingZero) {
			hpDigitSprites_[i]->SetColor({ mainColor.x * 0.45f, mainColor.y * 0.45f, mainColor.z * 0.45f, 0.22f });
		} else {
			hpDigitSprites_[i]->SetColor({ mainColor.x, mainColor.y, mainColor.z, 1.0f });
		}
		hpDigitSprites_[i]->Update();
	}

	// 単体連続HPバー更新
	const float fillWidth = kBarInnerW * hpRatio;
	const float trailWidth = kBarInnerW * displayedHpRatio_;
	const float barX = basePos_.x + kBarOffsetX;
	const float barY = basePos_.y + kBarOffsetY;

	barTopBorderSprite_->SetColor({ borderColor.x, borderColor.y, borderColor.z, 0.55f });
	barBottomBorderSprite_->SetColor({ borderColor.x, borderColor.y, borderColor.z, 0.55f });

	barTrailSprite_->SetSize({ trailWidth, kBarInnerH });
	barTrailSprite_->SetColor({ 1.0f, 0.22f + 0.35f * flashT, 0.42f + 0.30f * flashT, 0.88f });

	barFillSprite_->SetSize({ fillWidth, kBarInnerH });
	barFillSprite_->SetColor(mainColor);

	barGlowSprite_->SetSize({ fillWidth, 2.0f });
	barGlowSprite_->SetColor(glowColor);

	if (fillWidth > kBarTipW) {
		barTipSprite_->SetPosition({ barX + 1.0f + fillWidth - kBarTipW, barY + 2.0f });
		barTipSprite_->SetSize({ kBarTipW, kBarInnerH });
		barTipSprite_->SetColor({ 1.0f, 1.0f, 1.0f, 0.95f });
	} else {
		barTipSprite_->SetSize({ 0.0f, kBarInnerH });
	}

	for (int i = 0; i < kScaleTickCount; ++i) {
		scaleTickSprites_[i]->SetColor({ mainColor.x, mainColor.y, mainColor.z, 0.45f });
		scaleTickSprites_[i]->Update();
	}

	// 各種スプライト・テキスト更新
	bgSprite_->Update();
	leftAccentSprite_->Update();
	topBorderSprite_->Update();
	bottomBorderSprite_->Update();
	rightCornerTopSprite_->Update();
	rightCornerBottomSprite_->Update();
	dividerSprite_->Update();

	hpHeaderText_->Update();
	statusCritText_->Update();
	statusIndicatorSprite_->Update();

	barBgSprite_->Update();
	barTopBorderSprite_->Update();
	barBottomBorderSprite_->Update();
	barTrailSprite_->Update();
	barFillSprite_->Update();
	barGlowSprite_->Update();
	barTipSprite_->Update();
}

void PlayerHpUI::Draw() {
	if (!isVisible_) return;

	bgSprite_->Draw();
	leftAccentSprite_->Draw();
	topBorderSprite_->Draw();
	bottomBorderSprite_->Draw();
	rightCornerTopSprite_->Draw();
	rightCornerBottomSprite_->Draw();
	dividerSprite_->Draw();

	for (int i = 0; i < kHpDigits; ++i) {
		hpDigitSprites_[i]->Draw();
	}

	hpHeaderText_->Draw();
	statusCritText_->Draw();
	statusIndicatorSprite_->Draw();

	barBgSprite_->Draw();
	barTopBorderSprite_->Draw();
	barBottomBorderSprite_->Draw();
	barTrailSprite_->Draw();
	barFillSprite_->Draw();
	barGlowSprite_->Draw();
	barTipSprite_->Draw();
	for (int i = 0; i < kScaleTickCount; ++i) {
		scaleTickSprites_[i]->Draw();
	}
}

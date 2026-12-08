#include "ScoreUI.h"
#include "HomingAmmoUI.h"
#include "Sprite.h"
#include "TimeManager.h"
#include <algorithm>
#include <cmath>
#include <string>

using namespace MyEngine;

namespace {
	constexpr float kPanelWidth = 198.0f;
	constexpr float kPanelHeight = 44.0f;
	constexpr float kDividerOffsetX = 64.0f;

	constexpr float kDigitW = 20.0f;
	constexpr float kDigitH = 30.0f;
	constexpr float kDigitStride = 22.0f;
	constexpr float kDigitsStartOffsetX = 74.0f;
	constexpr float kDigitsOffsetY = 7.0f;

	constexpr float kScoreFlashDuration = 0.24f;
}

ScoreUI::ScoreUI() = default;
ScoreUI::~ScoreUI() = default;

void ScoreUI::Initialize(const Vector2& rightTopPos) {
	rightTopPos_ = rightTopPos;
	isVisible_ = true;
	displayedScore_ = 0.0f;
	prevTargetScore_ = 0;
	scoreFlashTimer_ = 0.0f;
	pulseTimer_ = 0.0f;
	isInitializedScore_ = false;
	for (int i = 0; i < kMaxDigits; ++i) {
		prevDisplayedDigits_[i] = -1;
	}

	const Vector2 basePos = { rightTopPos_.x - kPanelWidth, rightTopPos_.y };

	// ------------------------------------------------------------
	// パネル外枠・背景（PlayerHpUIと左右対称）
	// ------------------------------------------------------------
	bgSprite_ = std::make_unique<Sprite>();
	bgSprite_->Initialize("white.png", basePos, { 0.0f, 0.0f });
	bgSprite_->SetSize({ kPanelWidth, kPanelHeight });
	bgSprite_->SetColor({ 0.03f, 0.07f, 0.12f, 0.84f });

	rightAccentSprite_ = std::make_unique<Sprite>();
	rightAccentSprite_->Initialize("white.png", { basePos.x + kPanelWidth - 3.0f, basePos.y }, { 0.0f, 0.0f });
	rightAccentSprite_->SetSize({ 3.0f, kPanelHeight });
	rightAccentSprite_->SetColor({ 0.0f, 0.92f, 1.0f, 0.95f });

	topBorderSprite_ = std::make_unique<Sprite>();
	topBorderSprite_->Initialize("white.png", basePos, { 0.0f, 0.0f });
	topBorderSprite_->SetSize({ kPanelWidth, 1.0f });
	topBorderSprite_->SetColor({ 0.2f, 0.75f, 0.95f, 0.48f });

	bottomBorderSprite_ = std::make_unique<Sprite>();
	bottomBorderSprite_->Initialize("white.png", { basePos.x, basePos.y + kPanelHeight - 1.0f }, { 0.0f, 0.0f });
	bottomBorderSprite_->SetSize({ kPanelWidth, 1.0f });
	bottomBorderSprite_->SetColor({ 0.2f, 0.75f, 0.95f, 0.34f });

	leftCornerTopSprite_ = std::make_unique<Sprite>();
	leftCornerTopSprite_->Initialize("white.png", basePos, { 0.0f, 0.0f });
	leftCornerTopSprite_->SetSize({ 2.0f, 10.0f });
	leftCornerTopSprite_->SetColor({ 0.0f, 0.92f, 1.0f, 0.80f });

	leftCornerBottomSprite_ = std::make_unique<Sprite>();
	leftCornerBottomSprite_->Initialize("white.png", { basePos.x, basePos.y + kPanelHeight - 10.0f }, { 0.0f, 0.0f });
	leftCornerBottomSprite_->SetSize({ 2.0f, 10.0f });
	leftCornerBottomSprite_->SetColor({ 0.0f, 0.92f, 1.0f, 0.80f });

	dividerSprite_ = std::make_unique<Sprite>();
	dividerSprite_->Initialize("white.png", { basePos.x + kDividerOffsetX, basePos.y + 6.0f }, { 0.0f, 0.0f });
	dividerSprite_->SetSize({ 1.0f, 32.0f });
	dividerSprite_->SetColor({ 0.25f, 0.45f, 0.55f, 0.50f });

	// ------------------------------------------------------------
	// 左セクション：SCOREラベル
	// ------------------------------------------------------------
	scoreLabelText_ = std::make_unique<PixelText>();
	scoreLabelText_->Initialize("SCORE", { basePos.x + 11.0f, basePos.y + 13.0f }, 0.80f);
	scoreLabelText_->SetColor({ 0.2f, 0.95f, 1.0f, 0.95f });

	scoreLabelAccentSprite_ = std::make_unique<Sprite>();
	scoreLabelAccentSprite_->Initialize("white.png", { basePos.x + 11.0f, basePos.y + 26.0f }, { 0.0f, 0.0f });
	scoreLabelAccentSprite_->SetSize({ 42.0f, 2.0f });
	scoreLabelAccentSprite_->SetColor({ 0.0f, 0.85f, 1.0f, 0.70f });

	// ------------------------------------------------------------
	// 右セクション：高視認性5桁デジタルスコア
	// ------------------------------------------------------------
	digitSprites_.resize(kMaxDigits);
	for (int i = 0; i < kMaxDigits; ++i) {
		digitSprites_[i] = std::make_unique<Sprite>();
		digitSprites_[i]->Initialize(
			"numbers/0.png",
			{ basePos.x + kDigitsStartOffsetX + static_cast<float>(i) * kDigitStride, basePos.y + kDigitsOffsetY },
			{ 0.0f, 0.0f }
		);
		digitSprites_[i]->SetSize({ kDigitW, kDigitH });
		digitSprites_[i]->SetColor({ 0.80f, 0.98f, 1.0f, 1.0f });
	}

	ApplyPositions();
}

void ScoreUI::SetRightTopPosition(const Vector2& rightTopPos) {
	rightTopPos_ = rightTopPos;
	ApplyPositions();
}

void ScoreUI::ApplyPositions() {
	if (!bgSprite_) return;

	const Vector2 basePos = { rightTopPos_.x - kPanelWidth, rightTopPos_.y };

	bgSprite_->SetPosition(basePos);
	rightAccentSprite_->SetPosition({ basePos.x + kPanelWidth - 3.0f, basePos.y });
	topBorderSprite_->SetPosition(basePos);
	bottomBorderSprite_->SetPosition({ basePos.x, basePos.y + kPanelHeight - 1.0f });
	leftCornerTopSprite_->SetPosition(basePos);
	leftCornerBottomSprite_->SetPosition({ basePos.x, basePos.y + kPanelHeight - 10.0f });
	dividerSprite_->SetPosition({ basePos.x + kDividerOffsetX, basePos.y + 6.0f });

	scoreLabelText_->SetPosition({ basePos.x + 11.0f, basePos.y + 13.0f });
	scoreLabelAccentSprite_->SetPosition({ basePos.x + 11.0f, basePos.y + 26.0f });

	for (int i = 0; i < kMaxDigits; ++i) {
		digitSprites_[i]->SetPosition({ basePos.x + kDigitsStartOffsetX + static_cast<float>(i) * kDigitStride, basePos.y + kDigitsOffsetY });
	}
}

void ScoreUI::Update(int targetScore) {
	float dt = TimeManager::GetInstance()->GetDeltaTime();
	dt = std::clamp(dt, 0.0f, 0.05f);
	pulseTimer_ += dt;

	const int clampedScore = std::clamp(targetScore, 0, 99999);

	if (!isInitializedScore_) {
		isInitializedScore_ = true;
		prevTargetScore_ = clampedScore;
		displayedScore_ = static_cast<float>(clampedScore);
	}

	// スコア増加時にフラッシュ演出をトリガー
	if (clampedScore > prevTargetScore_) {
		scoreFlashTimer_ = kScoreFlashDuration;
	}
	prevTargetScore_ = clampedScore;

	// 軽快なカウントアップ補間
	const float diff = static_cast<float>(clampedScore) - displayedScore_;
	if (std::abs(diff) <= 0.5f) {
		displayedScore_ = static_cast<float>(clampedScore);
	} else {
		const float step = diff * std::clamp(dt * 18.0f, 0.0f, 1.0f);
		displayedScore_ += (std::abs(step) < 1.0f) ? (diff > 0.0f ? 1.0f : -1.0f) : step;
		if ((diff > 0.0f && displayedScore_ > static_cast<float>(clampedScore)) ||
			(diff < 0.0f && displayedScore_ < static_cast<float>(clampedScore))) {
			displayedScore_ = static_cast<float>(clampedScore);
		}
	}

	if (scoreFlashTimer_ > 0.0f) {
		scoreFlashTimer_ = (std::max)(0.0f, scoreFlashTimer_ - dt);
	}
	const float flashT = scoreFlashTimer_ / kScoreFlashDuration;

	// パネル装飾カラー更新（スコア加算時に爽やかに発光）
	bgSprite_->SetColor({
		0.03f + 0.08f * flashT,
		0.07f + 0.14f * flashT,
		0.12f + 0.16f * flashT,
		0.84f
	});
	rightAccentSprite_->SetColor({
		0.0f + 0.85f * flashT,
		0.92f + 0.08f * flashT,
		1.0f,
		0.95f
	});
	topBorderSprite_->SetColor({
		0.20f + 0.75f * flashT,
		0.75f + 0.25f * flashT,
		0.95f + 0.05f * flashT,
		0.48f + 0.48f * flashT
	});
	bottomBorderSprite_->SetColor({
		0.20f + 0.75f * flashT,
		0.75f + 0.25f * flashT,
		0.95f + 0.05f * flashT,
		0.34f + 0.45f * flashT
	});
	leftCornerTopSprite_->SetColor({ 0.0f + 0.80f * flashT, 0.92f + 0.08f * flashT, 1.0f, 0.85f });
	leftCornerBottomSprite_->SetColor({ 0.0f + 0.80f * flashT, 0.92f + 0.08f * flashT, 1.0f, 0.85f });
	scoreLabelText_->SetColor({ 0.25f + 0.70f * flashT, 0.95f + 0.05f * flashT, 1.0f, 0.95f });
	scoreLabelAccentSprite_->SetColor({ 0.0f + 0.80f * flashT, 0.85f + 0.15f * flashT, 1.0f, 0.75f });

	// 5桁デジタル数字更新（先頭ゼロを暗くして実数値を一目で読みやすく）
	const int displayInt = std::clamp(static_cast<int>(std::round(displayedScore_)), 0, 99999);
	int temp = displayInt;
	int digits[kMaxDigits] = {};
	for (int i = kMaxDigits - 1; i >= 0; --i) {
		digits[i] = temp % 10;
		temp /= 10;
	}

	bool foundNonZero = false;
	for (int i = 0; i < kMaxDigits; ++i) {
		if (digits[i] != prevDisplayedDigits_[i]) {
			digitSprites_[i]->SetTexture("numbers/" + std::to_string(digits[i]) + ".png");
			prevDisplayedDigits_[i] = digits[i];
		}

		if (digits[i] != 0) {
			foundNonZero = true;
		}
		const bool isLeadingZero = (!foundNonZero && i < kMaxDigits - 1);
		if (isLeadingZero) {
			digitSprites_[i]->SetColor({ 0.15f, 0.45f, 0.55f, 0.22f });
		} else {
			// 高視認性の明るい白寄りシアン（加算時は純白寄りにフラッシュ）
			digitSprites_[i]->SetColor({
				0.78f + 0.22f * flashT,
				0.98f + 0.02f * flashT,
				1.0f,
				1.0f
			});
		}
		digitSprites_[i]->Update();
	}

	// 各種スプライト更新
	bgSprite_->Update();
	rightAccentSprite_->Update();
	topBorderSprite_->Update();
	bottomBorderSprite_->Update();
	leftCornerTopSprite_->Update();
	leftCornerBottomSprite_->Update();
	dividerSprite_->Update();
	scoreLabelText_->Update();
	scoreLabelAccentSprite_->Update();
}

void ScoreUI::Draw() {
	if (!isVisible_) return;

	bgSprite_->Draw();
	rightAccentSprite_->Draw();
	topBorderSprite_->Draw();
	bottomBorderSprite_->Draw();
	leftCornerTopSprite_->Draw();
	leftCornerBottomSprite_->Draw();
	dividerSprite_->Draw();

	scoreLabelText_->Draw();
	scoreLabelAccentSprite_->Draw();

	for (int i = 0; i < kMaxDigits; ++i) {
		digitSprites_[i]->Draw();
	}
}

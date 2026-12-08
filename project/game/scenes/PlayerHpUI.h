#pragma once

#include <memory>
#include <vector>
#include "Vector2.h"
#include "Vector4.h"

namespace MyEngine {
	class Sprite;
}
class Player;
class PixelText;

/// <summary>
/// プレイヤーHP サイバーパンクHUD
/// HomingAmmoUIと統一されたパネル・単体ネオンHPバー・ダメージ追従バー・危険時警告パルスを描画
/// </summary>
class PlayerHpUI {
public:
	PlayerHpUI();
	~PlayerHpUI();

	/// <summary>
	/// 初期化
	/// </summary>
	/// <param name="basePos">UI全体の左上座標</param>
	void Initialize(const MyEngine::Vector2& basePos = { 12.0f, 10.0f });

	/// <summary>
	/// 更新
	/// </summary>
	/// <param name="player">プレイヤー参照</param>
	void Update(const Player* player);

	/// <summary>
	/// 描画
	/// </summary>
	void Draw();

	/// <summary>
	/// 座標の更新
	/// </summary>
	void SetPosition(const MyEngine::Vector2& pos);
	const MyEngine::Vector2& GetPosition() const { return basePos_; }

	/// <summary>
	/// 表示・非表示
	/// </summary>
	void SetVisible(bool visible) { isVisible_ = visible; }
	bool IsVisible() const { return isVisible_; }

private:
	void ApplyPositions();

private:
	static constexpr int kHpDigits = 3;
	static constexpr int kScaleTickCount = 3; // 25% / 50% / 75% の微小目盛り

	MyEngine::Vector2 basePos_ = { 12.0f, 10.0f };
	bool isVisible_ = true;

	// パネル外枠・装飾
	std::unique_ptr<MyEngine::Sprite> bgSprite_;
	std::unique_ptr<MyEngine::Sprite> leftAccentSprite_;
	std::unique_ptr<MyEngine::Sprite> topBorderSprite_;
	std::unique_ptr<MyEngine::Sprite> bottomBorderSprite_;
	std::unique_ptr<MyEngine::Sprite> rightCornerTopSprite_;
	std::unique_ptr<MyEngine::Sprite> rightCornerBottomSprite_;
	std::unique_ptr<MyEngine::Sprite> dividerSprite_;

	// 左セクション：3桁デジタル表示
	std::vector<std::unique_ptr<MyEngine::Sprite>> hpDigitSprites_;
	int prevDisplayedDigits_[kHpDigits] = { -1, -1, -1 };

	// 右セクション：HPラベル・警告表示 & 単体連続HPバー
	std::unique_ptr<PixelText> hpHeaderText_;
	std::unique_ptr<PixelText> statusCritText_;
	std::unique_ptr<MyEngine::Sprite> statusIndicatorSprite_;

	std::unique_ptr<MyEngine::Sprite> barBgSprite_;
	std::unique_ptr<MyEngine::Sprite> barTopBorderSprite_;
	std::unique_ptr<MyEngine::Sprite> barBottomBorderSprite_;
	std::unique_ptr<MyEngine::Sprite> barTrailSprite_;
	std::unique_ptr<MyEngine::Sprite> barFillSprite_;
	std::unique_ptr<MyEngine::Sprite> barGlowSprite_;
	std::unique_ptr<MyEngine::Sprite> barTipSprite_;
	std::vector<std::unique_ptr<MyEngine::Sprite>> scaleTickSprites_;

	// 内部アニメーション状態
	float displayedHpRatio_ = 1.0f; // ダメージ追従（遅延減少）用HP割合
	float prevHpRatio_ = 1.0f;
	float damageFlashTimer_ = 0.0f;
	float trailHoldTimer_ = 0.0f;
	float pulseTimer_ = 0.0f;
	bool isCritical_ = false;
	bool isInitializedHp_ = false;
};

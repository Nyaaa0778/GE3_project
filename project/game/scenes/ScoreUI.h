#pragma once

#include <memory>
#include <vector>
#include "Vector2.h"
#include "Vector4.h"

namespace MyEngine {
	class Sprite;
}
class PixelText;

/// <summary>
/// ゲームプレイ中スコア サイバーパンクHUD
/// 左上のPlayerHpUIと左右対称に揃うダークガラスパネル・高視認性デジタル数字・スコア加算フラッシュを描画
/// </summary>
class ScoreUI {
public:
	ScoreUI();
	~ScoreUI();

	/// <summary>
	/// 初期化
	/// </summary>
	/// <param name="rightTopPos">UI全体の右上基準座標</param>
	void Initialize(const MyEngine::Vector2& rightTopPos = { 1268.0f, 10.0f });

	/// <summary>
	/// 更新
	/// </summary>
	/// <param name="targetScore">現在のスコア値</param>
	void Update(int targetScore);

	/// <summary>
	/// 描画
	/// </summary>
	void Draw();

	/// <summary>
	/// 右上基準座標の更新
	/// </summary>
	void SetRightTopPosition(const MyEngine::Vector2& rightTopPos);
	const MyEngine::Vector2& GetRightTopPosition() const { return rightTopPos_; }

	/// <summary>
	/// 表示・非表示
	/// </summary>
	void SetVisible(bool visible) { isVisible_ = visible; }
	bool IsVisible() const { return isVisible_; }

private:
	void ApplyPositions();

private:
	static constexpr int kMaxDigits = 5;

	MyEngine::Vector2 rightTopPos_ = { 1268.0f, 10.0f };
	bool isVisible_ = true;

	// パネル外枠・装飾（PlayerHpUIと左右対称デザイン）
	std::unique_ptr<MyEngine::Sprite> bgSprite_;
	std::unique_ptr<MyEngine::Sprite> rightAccentSprite_;
	std::unique_ptr<MyEngine::Sprite> topBorderSprite_;
	std::unique_ptr<MyEngine::Sprite> bottomBorderSprite_;
	std::unique_ptr<MyEngine::Sprite> leftCornerTopSprite_;
	std::unique_ptr<MyEngine::Sprite> leftCornerBottomSprite_;
	std::unique_ptr<MyEngine::Sprite> dividerSprite_;

	// 左セクション：SCOREラベル & アンダーライン
	std::unique_ptr<PixelText> scoreLabelText_;
	std::unique_ptr<MyEngine::Sprite> scoreLabelAccentSprite_;

	// 右セクション：高視認性5桁デジタルスコア（index 0 = 最上位桁 ... 4 = 1の位）
	std::vector<std::unique_ptr<MyEngine::Sprite>> digitSprites_;
	int prevDisplayedDigits_[kMaxDigits] = { -1, -1, -1, -1, -1 };

	// アニメーション状態
	float displayedScore_ = 0.0f;
	int prevTargetScore_ = 0;
	float scoreFlashTimer_ = 0.0f;
	float pulseTimer_ = 0.0f;
	bool isInitializedScore_ = false;
};

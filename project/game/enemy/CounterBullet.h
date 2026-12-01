#pragma once

#include <memory>
#include <Vector3.h>
#include "WorldTransform.h"
#include "Collider.h"

class Camera;
class WireframeObject;

/// <summary>
/// カウンター敵によって跳ね返された敵弾
/// </summary>
class CounterBullet : public Collider {
public:
	CounterBullet();
	~CounterBullet() override;

	/// <summary>
	/// 初期化
	/// </summary>
	/// <param name="camera">カメラ</param>
	/// <param name="startPos">発射（反射）座標</param>
	/// <param name="targetPos">目標座標（プレイヤー位置など）</param>
	/// <param name="speed">弾速（m/s）</param>
	void Initialize(Camera* camera, const Vector3& startPos, const Vector3& targetPos, float speed = 55.0f);

	/// <summary>
	/// 更新
	/// </summary>
	void Update();

	/// <summary>
	/// 描画
	/// </summary>
	void Draw();

	// コライダーの仮想関数をオーバーライド
	void OnCollision() override;
	Vector3 GetWorldPosition() override;
	Vector3 GetPrevWorldPosition() override;

	bool IsDead() const { return isDead_; }

private:
	WorldTransform worldTransform_;
	Vector3 velocity_ = { 0.0f, 0.0f, -1.0f };
	Vector3 prevWorldPos_ = {};

	// 見た目用ワイヤーフレーム（回転する危険な赤コア＆リング）
	std::unique_ptr<WireframeObject> coreWireframe_;
	std::unique_ptr<WireframeObject> ringWireframe_;

	float lifeTimer_ = 0.0f;
	static constexpr float kLifeTime = 3.5f;
	static constexpr float kColliderRadius = 0.45f;
	bool isDead_ = false;
};

#pragma once

#include <memory>
#include <list>

#include <Vector3.h>

#include "WorldTransform.h"
#include "Collider.h"

namespace MyEngine {
	class Object3d;
	class Camera;
}
class EnemyBase;

struct PlayerBulletParam {
	MyEngine::Camera* camera = nullptr;
	MyEngine::Vector3 position = {};
	MyEngine::Vector3 velocity = {};
	EnemyBase* target = nullptr;
};

class IPlayerBullet : public Collider {
public:
	// コライダーの仮想関数をオーバーライド
	void OnCollision() override;
	MyEngine::Vector3 GetWorldPosition() override;
	MyEngine::Vector3 GetPrevWorldPosition() override;

public:
	IPlayerBullet() = default;
	virtual ~IPlayerBullet() override = default;

	IPlayerBullet(IPlayerBullet&&) noexcept = default;
	IPlayerBullet& operator=(IPlayerBullet&&) noexcept = default;

	virtual void Initialize(const PlayerBulletParam& param) = 0;

	virtual void Update(const std::list<EnemyBase*>& enemies) = 0;

	void Draw();

	MyEngine::Vector3 GetPosition() const { return worldTransform_.translation; }

	bool IsDead() const { return isDead_; }

	// カウンターによって跳ね返され「敵の攻撃」になっているか
	bool IsReflected() const { return isReflected_; }

	// ホーミング弾などがカウンター接触直後に反射ターゲット確定待ちか
	bool IsPendingReflect() const { return isPendingReflect_; }

	// 弾を赤色に変化させ、敵の攻撃としてプレイヤー方向へ跳ね返す
	virtual void Reflect(const MyEngine::Vector3& reflectPos, const MyEngine::Vector3& targetPos, float speed = 42.0f);

	// 反射後の追尾用ターゲット座標（プレイヤーの最新位置）を更新
	virtual void UpdateReflectTarget(const MyEngine::Vector3& targetPos) { (void)targetPos; }

protected:
	std::unique_ptr<MyEngine::Object3d> model_;
	MyEngine::WorldTransform worldTransform_;
	MyEngine::Vector3 velocity_ = {};
	MyEngine::Vector3 prevWorldPos_ = {};

	// 消滅タイマー
	float deathTimer_ = 0.0f;
	// 消滅フラグ
	bool isDead_ = false;
	// 跳ね返されて敵の攻撃になったフラグ
	bool isReflected_ = false;
	// 反射ターゲット確定待ちフラグ
	bool isPendingReflect_ = false;
};

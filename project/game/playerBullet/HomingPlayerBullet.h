#pragma once

#include "IPlayerBullet.h"

class EnemyBase;

class HomingPlayerBullet : public IPlayerBullet {
public:
	HomingPlayerBullet() = default;
	~HomingPlayerBullet() override = default;

	HomingPlayerBullet(HomingPlayerBullet&&) noexcept = default;
	HomingPlayerBullet& operator=(HomingPlayerBullet&&) noexcept = default;

	// 基底クラスの仮想関数のオーバーライド
	void Initialize(const PlayerBulletParam& param) override;
	void Update(const std::list<EnemyBase*>& enemies) override;
	void Reflect(const MyEngine::Vector3& reflectPos, const MyEngine::Vector3& targetPos, float speed = 38.0f) override;
	void UpdateReflectTarget(const MyEngine::Vector3& targetPos) override { reflectTargetPos_ = targetPos; }

	void SetTarget(EnemyBase* target) { target_ = target; }
	EnemyBase* GetTarget() const { return target_; }

private:
	EnemyBase* target_ = nullptr;
	MyEngine::Vector3 startPos_ = {};
	MyEngine::Vector3 targetPos_ = {};
	MyEngine::Vector3 forwardDir_ = { 0.0f, 0.0f, 1.0f };
	MyEngine::Vector3 sideDir_ = { 1.0f, 0.0f, 0.0f };
	float curveSignX_ = 1.0f;
	float arcWidth_ = 5.0f;
	float progress_ = 0.0f;
	float progressSpeed_ = 2.0f;
	bool hasArrived_ = false;

	// カウンター反射後の赤色追尾パラメータ
	MyEngine::Vector3 reflectTargetPos_ = {};
	float reflectSpeed_ = 38.0f;
	float reflectElapsed_ = 0.0f;
	static constexpr float kReflectHomingDuration = 0.45f; // 反射直後の緩追尾時間（秒）
};

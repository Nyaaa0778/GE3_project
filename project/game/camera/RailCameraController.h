#pragma once

#include <memory>
#include <vector>
#include <string>

#include <Vector3.h>
#include <Vector2.h>

#include "WorldTransform.h"

namespace MyEngine {
	class Camera;
}

class RailCameraController {
public:
	RailCameraController();
	~RailCameraController();
	void Initialize(MyEngine::Camera* camera, const std::vector<MyEngine::Vector3>& initialPoints, const std::string& levelFilename);

	void Update(bool activeController = true);

	void DrawDebugSpline();

public:
	const MyEngine::WorldTransform* GetWorldTransform() const { return &worldTransform_; }
	MyEngine::WorldTransform* GetWorldTransform() { return &worldTransform_; }

	const std::vector<MyEngine::Vector3>& GetControlPoints() const { return controlPoints_; }
	void SetControlPoints(const std::vector<MyEngine::Vector3>& points) { controlPoints_ = points; }

	bool GetIsLoop() const { return isLoop_; }
	void SetIsLoop(bool isLoop) { isLoop_ = isLoop; }

	bool GetIsPlaying() const { return isPlaying_; }
	void SetIsPlaying(bool isPlaying) { isPlaying_ = isPlaying; }

	float GetSplineTime() const { return splineTime_; }
	void SetSplineTime(float time) { splineTime_ = time; }

	float GetSpeed() const { return speed_; }
	void SetSpeed(float speed) { speed_ = speed; }

	// レール末尾の進行方向接線ベクトル（正規化済み）
	MyEngine::Vector3 GetEndTangent() const;

	// 自機の前方オフセットを考慮したゴール目標位置の算出
	MyEngine::Vector3 CalculateGoalPosition(float playerDistance = 20.0f) const;

private:
	// スプライン計算用のヘルパー
	MyEngine::Vector3 EvaluateSpline(const std::vector<MyEngine::Vector3>& points, float time) const;
	MyEngine::Vector3 EvaluateSplineTangent(const std::vector<MyEngine::Vector3>& points, float time) const;
	MyEngine::Vector3 CatmullRomSpline(const std::vector<MyEngine::Vector3>& points, size_t index, float t) const;
	MyEngine::Vector3 CatmullRomTangent(const std::vector<MyEngine::Vector3>& points, size_t index, float t) const;

	// スクリーン投影ヘルパー
	bool WorldToScreen(const MyEngine::Vector3& worldPos, MyEngine::Vector2& outScreen) const;

	// 現在のスプライン位置・向きをトランスフォームに反映し、必要に応じてカメラを同期
	void ApplySplineTransform(bool syncCamera);
	void SyncCamera();

private:
	// ワールド変換データ
	MyEngine::WorldTransform worldTransform_;

	// カメラ	
	MyEngine::Camera* camera_ = nullptr;

	// スプラインデータ
	std::vector<MyEngine::Vector3> controlPoints_;
	float splineTime_ = 0.0f;
	bool isPlaying_ = true;
	float speed_ = 0.32f;
	bool isLoop_ = true;

	std::string levelFilename_;

	// エディタ用状態
	int selectedPointIndex_ = -1;
	int draggedPointIndex_ = -1;
	bool isRightMouseDown_ = false;
	MyEngine::Vector2 rightMouseClickPos_;
};


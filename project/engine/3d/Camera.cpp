#include "Camera.h"

#include "MathUtility.h"
#include "DirectXCommon.h"

namespace MyEngine {

using namespace MathUtility;

Camera::Camera()
	: transform_({{1.0f, 1.0f, 1.0f},
		{0.0f, 0.0f, 0.0f},
		{0.0f, 0.0f, 0.0f}}), // transform
	fovY_(0.45f),                     // 水平方向視野角
	aspectRatio_(static_cast<float>(DirectXCommon::GetInstance()->GetClientWidth()) /
		static_cast<float>(DirectXCommon::GetInstance()->GetClientHeight())), // アスペクト比
	nearClip_(0.1f),  // ニアクリップ距離
	farClip_(100.0f), // ファークリップ距離
	matWorld(MakeAffineMatrix(transform_.scale, transform_.rotation,
		transform_.translation)), // ワールド行列
	matView(MakeInverseMatrix(matWorld)),           // ビュー行列
	matProjection(fovY_, aspectRatio_, nearClip_,
		farClip_), // プロジェクション行列
	viewProjectionMatrix_(matView*
		matProjection) // ビュープロジェクション行列
{
}

//void Camera::Update() {
//	worldMatrix_ = MakeAffineMatrix(transform_.scale, transform_.rotation,
//		transform_.translation);
//	viewMatrix_ = MakeInverseMatrix(worldMatrix_);
//	projectionMatrix_ =
//		MakePerspectiveFovMatrix(fovY_, aspectRatio_, nearClip_, farClip_);
//	viewProjectionMatrix_ = viewMatrix_ * projectionMatrix_;
//
//	if (cameraData_) {
//		cameraData_->worldPosition = transform_.translation;
//	}
//}

void Camera::CalculateMatrix() {
	matWorld = MakeAffineMatrix(transform_.scale, transform_.rotation, transform_.translation);
	matView = MakeInverseMatrix(matWorld);
	matProjection = MakePerspectiveFovMatrix(fovY_, aspectRatio_, nearClip_, farClip_);
	viewProjectionMatrix_ = matView * matProjection;

	if (cameraData_) {
		cameraData_->worldPosition = transform_.translation;
	}
}

void Camera::CreateConstantBuffer() {
	// 定数バッファの作成
	cameraBuffer_ = DirectXCommon::GetInstance()->CreateBufferResource(sizeof(CameraForGPU));

	// マッピングしてC++から書き込めるようにする
	cameraBuffer_->Map(0, nullptr, reinterpret_cast<void**>(&cameraData_));

	// 初期値を書き込む
	cameraData_->worldPosition = transform_.translation;
}

void Camera::UpdateViewProjection() {
	viewProjectionMatrix_ = matView * matProjection;

	if (cameraData_) {
		cameraData_->worldPosition = { matWorld.m[3][0], matWorld.m[3][1], matWorld.m[3][2] };
	}
}

} // namespace MyEngine

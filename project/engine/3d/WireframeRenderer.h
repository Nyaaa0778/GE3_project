#pragma once

#include <d3d12.h>
#include <memory>
#include <wrl.h>
#include <dxcapi.h>

#include <BlendMode.h>

namespace MyEngine {

class DirectXCommon;
class Camera;

class WireframeRenderer {
public:
	//================================================================================
	// シングルトン
	//================================================================================

	// 唯一のインスタンス取得
	static WireframeRenderer* GetInstance();

	/// <summary>
	/// コンストラクタ
	/// </summary>
	WireframeRenderer() = default;
	/// <summary>
	/// デストラクタ
	/// </summary>
	~WireframeRenderer() = default;

	/// <summary>
	/// 終了
	/// </summary>
	static void Finalize();

	// unique_ptrからの削除を許可
	friend std::default_delete<WireframeRenderer>;

private:
	static std::unique_ptr<WireframeRenderer> instance;

	/// <summary>
	/// コピーコンストラクタ禁止
	/// </summary>
	/// <param name="">コピー元（使用不可）</param>
	WireframeRenderer(WireframeRenderer&) = delete;
	/// <summary>
	/// 代入演算子禁止
	/// </summary>
	/// <param name="">代入元（使用不可）</param>
	/// <returns>このオブジェクトを返す</returns>
	WireframeRenderer& operator=(WireframeRenderer&) = delete;

public:
	//================================================================================
	// Blend Mode
	//================================================================================

private:
	BlendMode blendMode_ = BlendMode::kNormal;

public:
	//================================================================================
	// 初期化 / 描画設定
	//================================================================================

	/// <summary>
	/// 初期化
	/// </summary>
	/// <param name="dxCommon">DirectXCommonのポインタ</param>
	void Initialize(DirectXCommon* dxCommon);

	/// <summary>
	/// 共通描画設定（ワイヤーフレームライン用）
	/// </summary>
	void SetupCommonRenderState(bool depthEnable = true, BlendMode blendMode = BlendMode::kNormal);

	/// <summary>
	/// 面のソリッド塗りつぶし描画設定（三角形リスト用）
	/// </summary>
	void SetupSolidFillRenderState(bool depthEnable = true, BlendMode blendMode = BlendMode::kNormal);

	//================================================================================
	// Getter
	//================================================================================

	// DirectXCommon
	DirectXCommon* GetDxCommon() const { return dxCommon_; }
	// デフォルトカメラ
	Camera* GetDefaultCamera() const { return defaultCamera_; }

	// Blend Mode
	BlendMode GetBlendMode() const { return blendMode_; }

	//================================================================================
	// Setter
	//================================================================================

	// デフォルトカメラ
	void SetDefaultCamera(Camera* defaultCamera) {
		defaultCamera_ = defaultCamera;
	}

private:
	//================================================================================
	// 型エイリアス
	//================================================================================

	// namespace
	template <class InterfaceType>
	using ComPtr = Microsoft::WRL::ComPtr<InterfaceType>;

private:
	//================================================================================
	// 外部参照
	//================================================================================

	// DirectXCommonのポインタ
	DirectXCommon* dxCommon_ = nullptr;
	// デフォルトカメラ
	Camera* defaultCamera_ = nullptr;

	ComPtr<IDxcBlob> vsBlob_;
	ComPtr<IDxcBlob> psBlob_;
};

} // namespace MyEngine

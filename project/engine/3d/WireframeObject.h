#pragma once

#include <cstdint>
#include <vector>

#include <Vector3.h>
#include <Vector4.h>
#include <WorldTransform.h>
#include <BlendMode.h>

namespace MyEngine {

class Camera;
class WireframeRenderer;

class WireframeObject {
public:
	WireframeObject() = default;
	~WireframeObject();

	void Initialize();

	void Update();

	void Draw();

	void CreateBox(const Vector3& size = {1.0f, 1.0f, 1.0f});

	void CreateSphere(float radius = 1.0f, uint32_t subdivision = 16);

	void CreateGrid(float size = 10.0f, uint32_t divisions = 10);
	void CreateGrid(float sizeX, float sizeZ, uint32_t divisionsX, uint32_t divisionsZ);

	/// <summary>
	/// 正二十面体（Icosahedron）メッシュの生成
	/// </summary>
	void CreateIcosahedron(float radius = 1.0f);

	/// <summary>
	/// 正十二面体（Dodecahedron）メッシュの生成
	/// </summary>
	void CreateDodecahedron(float radius = 1.0f);

	/// <summary>
	/// 正八面体（Octahedron）メッシュの生成
	/// </summary>
	void CreateOctahedron(float radius = 1.0f);

	/// <summary>
	/// 円環（Ring）メッシュの生成 (axis: 0=XY, 1=YZ, 2=XZ)
	/// </summary>
	void CreateRing(float radius = 1.0f, uint32_t subdivision = 32, int axis = 2);

	/// <summary>
	/// 任意の頂点・インデックスからカスタムラインメッシュを生成
	/// </summary>
	void CreateCustomMesh(const std::vector<Vector4>& vertices, const std::vector<uint32_t>& indices);

	/// <summary>
	/// 任意の頂点・ラインインデックス・面（三角形）インデックスからカスタムメッシュを生成
	/// </summary>
	void CreateCustomMesh(const std::vector<Vector4>& vertices, const std::vector<uint32_t>& lineIndices, const std::vector<uint32_t>& fillIndices);

	/// <summary>
	/// 動的ライン描画用のメッシュバッファを初期化
	/// </summary>
	/// <param name="maxLines">最大ライン本数</param>
	void CreateDynamicLineMesh(uint32_t maxLines);

	/// <summary>
	/// 動的ラインの頂点座標を更新 (未描画ラインはcountに含まない)
	/// </summary>
	/// <param name="lines">描画する各ラインの始点と終点のペア配列</param>
	void UpdateDynamicLines(const std::vector<std::pair<Vector3, Vector3>>& lines);

	struct InstanceData {
		Matrix4x4 WVP;
		Vector4 color = {1.0f, 1.0f, 1.0f, 1.0f};
	};

	/// <summary>
	/// インスタンシング描画用バッファの生成
	/// </summary>
	/// <param name="maxInstances">最大インスタンス数</param>
	void CreateInstanceBuffer(uint32_t maxInstances);

	/// <summary>
	/// インスタンシングデータの更新
	/// </summary>
	/// <param name="instances">各インスタンスのWVP行列と色配列</param>
	void UpdateInstances(const std::vector<InstanceData>& instances);

public:
	struct MaterialData {
		Vector4 color = {1.0f, 1.0f, 1.0f, 1.0f};
		float fogNear = 0.0f;
		float fogFar = 0.0f;
		float pad[2] = {0.0f, 0.0f};
	};

	void SetPosition(const Vector3& pos) { transform_.translation = pos; }
	void SetRotation(const Vector3& rotation) { transform_.rotation = rotation; }
	void SetScale(const Vector3& scale) { transform_.scale = scale; }
	void SetColor(const Vector4& color);
	void SetFog(float fogNear, float fogFar);
	void SetCamera(Camera* camera) { camera_ = camera; }

	void SetDepthEnable(bool enable) { depthEnable_ = enable; }
	bool GetDepthEnable() const { return depthEnable_; }

	void SetBlendMode(BlendMode blendMode) { blendMode_ = blendMode; }
	BlendMode GetBlendMode() const { return blendMode_; }

	// 描画するラインの比率 (0.0f: 0本 〜 1.0f: 全ライン描画、徐々に形成される演出用)
	void SetDrawRatio(float ratio) { drawRatio_ = ratio; }
	float GetDrawRatio() const { return drawRatio_; }

	// 面のソリッド塗りつぶし設定（ワイヤーフレームの内側の面を塗りつぶす）
	void SetFillEnabled(bool enable) { fillEnabled_ = enable; }
	bool IsFillEnabled() const { return fillEnabled_; }
	void SetFillColor(const Vector4& color);
	// Z-fighting防止用の面縮小率（デフォルト 0.985f）
	void SetFillScale(float scale) { fillScale_ = scale; }
	float GetFillScale() const { return fillScale_; }

	WorldTransform& GetWorldTransform() { return transform_; }

private:
	//================================================================================
	// 型エイリアス
	//================================================================================

	// namespace
	template <class InterfaceType>
	using ComPtr = Microsoft::WRL::ComPtr<InterfaceType>;

private:
	WireframeRenderer* wireframeRenderer_ = nullptr;
	WorldTransform transform_;

	Camera* camera_ = nullptr;

	bool depthEnable_ = true;
	BlendMode blendMode_ = BlendMode::kNormal;

	ComPtr<ID3D12Resource> vertexBuffer_;
	D3D12_VERTEX_BUFFER_VIEW vertexBufferView_{};

	ComPtr<ID3D12Resource> indexBuffer_;
	D3D12_INDEX_BUFFER_VIEW indexBufferView_{};
	uint32_t indexCount_ = 0;
	float drawRatio_ = 1.0f;

	ComPtr<ID3D12Resource> colorResource_;
	MaterialData* materialData_ = nullptr;

	Vector4* mappedVertexData_ = nullptr;
	uint32_t maxVertexCount_ = 0;

	ComPtr<ID3D12Resource> instanceBuffer_;
	InstanceData* mappedInstanceData_ = nullptr;
	uint32_t maxInstanceCount_ = 0;
	uint32_t instanceCount_ = 1;
	bool isInstanced_ = false;

	// 面のソリッド塗りつぶし用リソース
	bool fillEnabled_ = false;
	float fillScale_ = 0.985f;
	ComPtr<ID3D12Resource> fillIndexBuffer_;
	D3D12_INDEX_BUFFER_VIEW fillIndexBufferView_{};
	uint32_t fillIndexCount_ = 0;
	ComPtr<ID3D12Resource> fillColorResource_;
	MaterialData* fillMaterialData_ = nullptr;
	ComPtr<ID3D12Resource> fillInstanceBuffer_;
	InstanceData* mappedFillInstanceData_ = nullptr;

private:
	void CreateMeshBuffers(const std::vector<Vector4>& vertices, 
						   const std::vector<uint32_t>& indices,
						   const std::vector<uint32_t>& fillIndices = {});
};

} // namespace MyEngine

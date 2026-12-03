#include "WireframeObject.h"

#include <cmath>
#include <numbers>
#include <algorithm>

#include "WireframeRenderer.h"
#include "DirectXCommon.h"
#include "Camera.h"
#include "MathUtility.h"
#include <RootParameter.h>

namespace MyEngine {

using namespace MathUtility;

WireframeObject::~WireframeObject() {
	if (mappedVertexData_ && vertexBuffer_) {
		vertexBuffer_->Unmap(0, nullptr);
		mappedVertexData_ = nullptr;
	}
	if (mappedInstanceData_ && instanceBuffer_) {
		instanceBuffer_->Unmap(0, nullptr);
		mappedInstanceData_ = nullptr;
	}
	if (materialData_ && colorResource_) {
		colorResource_->Unmap(0, nullptr);
		materialData_ = nullptr;
	}
	if (mappedFillInstanceData_ && fillInstanceBuffer_) {
		fillInstanceBuffer_->Unmap(0, nullptr);
		mappedFillInstanceData_ = nullptr;
	}
	if (fillMaterialData_ && fillColorResource_) {
		fillColorResource_->Unmap(0, nullptr);
		fillMaterialData_ = nullptr;
	}
}

void WireframeObject::Initialize() {
	wireframeRenderer_ = WireframeRenderer::GetInstance();

	// 座標変換データの初期化
	transform_.Initialize();
	// デフォルトカメラの取得（設定されていれば）
	camera_ = wireframeRenderer_->GetDefaultCamera();
	// マテリアル用定数バッファの作成 (PS b0)
	auto dxCommon = DirectXCommon::GetInstance();
	colorResource_ = dxCommon->CreateBufferResource(sizeof(MaterialData));
	colorResource_->Map(0, nullptr, reinterpret_cast<void**>(&materialData_));
	// デフォルトカラー（白）、デフォルトはフォグなし (fogFar <= fogNear)
	if (materialData_)
	{
		materialData_->color = Vector4(1.0f, 1.0f, 1.0f, 1.0f);
		materialData_->fogNear = 0.0f;
		materialData_->fogFar = 0.0f;
		materialData_->pad[0] = 0.0f;
		materialData_->pad[1] = 0.0f;
	}

	// 面の塗りつぶし用マテリアル定数バッファの作成（デフォルトは黒）
	fillColorResource_ = dxCommon->CreateBufferResource(sizeof(MaterialData));
	fillColorResource_->Map(0, nullptr, reinterpret_cast<void**>(&fillMaterialData_));
	if (fillMaterialData_)
	{
		fillMaterialData_->color = Vector4(0.0f, 0.0f, 0.0f, 1.0f);
		fillMaterialData_->fogNear = 0.0f;
		fillMaterialData_->fogFar = 0.0f;
		fillMaterialData_->pad[0] = 0.0f;
		fillMaterialData_->pad[1] = 0.0f;
	}

	// 面の塗りつぶし用インスタンスバッファ（単体描画用）
	fillInstanceBuffer_ = dxCommon->CreateBufferResource(sizeof(InstanceData));
	fillInstanceBuffer_->Map(0, nullptr, reinterpret_cast<void**>(&mappedFillInstanceData_));
	if (mappedFillInstanceData_)
	{
		mappedFillInstanceData_[0].WVP = MakeIdentityMatrix();
		mappedFillInstanceData_[0].color = {1.0f, 1.0f, 1.0f, 1.0f};
	}

	// デフォルトは1インスタンス用バッファを作成（単体描画用）
	CreateInstanceBuffer(1);
	isInstanced_ = false;
	instanceCount_ = 1;
}
void WireframeObject::Update() {
	// 行列の更新
	transform_.UpdateMatrix();
	// カメラのViewProjection行列を取得
	Matrix4x4 viewProjectionMatrix = camera_ ? camera_->GetViewProjectionMatrix() : MakeIdentityMatrix();
	// WVP行列を計算して定数バッファに転送
	Matrix4x4 wvp = transform_.matWorld * viewProjectionMatrix;
	if (transform_.constMap)
	{
		transform_.constMap->World = transform_.matWorld;
		transform_.constMap->WVP = wvp;
	}
	if (!isInstanced_ && mappedInstanceData_)
	{
		mappedInstanceData_[0].WVP = wvp;
		mappedInstanceData_[0].color = {1.0f, 1.0f, 1.0f, 1.0f};
		instanceCount_ = 1;
	}
	if (mappedFillInstanceData_)
	{
		Matrix4x4 fillWorld = MakeScaleMatrix({fillScale_, fillScale_, fillScale_}) * transform_.matWorld;
		mappedFillInstanceData_[0].WVP = fillWorld * viewProjectionMatrix;
		mappedFillInstanceData_[0].color = {1.0f, 1.0f, 1.0f, 1.0f};
	}
}
void WireframeObject::Draw() {
	if (indexCount_ == 0 || !vertexBuffer_ || !indexBuffer_ || !instanceBuffer_ || instanceCount_ == 0 || drawRatio_ <= 0.0001f)
	{
		return;
	}

	uint32_t activeIndices = static_cast<uint32_t>(static_cast<float>(indexCount_) * (std::clamp)(drawRatio_, 0.0f, 1.0f));
	// 2頂点（1ライン）単位にアライン
	activeIndices = (activeIndices / 2) * 2;
	if (activeIndices == 0)
	{
		return;
	}

	// 単体描画時は外部でtransform_が直接更新された場合にも同期
	if (!isInstanced_ && mappedInstanceData_ && transform_.constMap)
	{
		mappedInstanceData_[0].WVP = transform_.constMap->WVP;
		mappedInstanceData_[0].color = {1.0f, 1.0f, 1.0f, 1.0f};
	}

	auto commandList = DirectXCommon::GetInstance()->GetCommandList();

	// 1. 面のソリッド塗りつぶし描画（有効時かつ単体描画時：先に黒面を描画して背景・裏側ラインを遮蔽）
	if (fillEnabled_ && !isInstanced_ && fillIndexCount_ > 0 && fillIndexBuffer_ && fillInstanceBuffer_ && fillColorResource_)
	{
		wireframeRenderer_->SetupSolidFillRenderState(depthEnable_, blendMode_);
		commandList->IASetVertexBuffers(0, 1, &vertexBufferView_);
		commandList->IASetIndexBuffer(&fillIndexBufferView_);
		commandList->SetGraphicsRootShaderResourceView(kRootParamInstanceData, fillInstanceBuffer_->GetGPUVirtualAddress());
		commandList->SetGraphicsRootConstantBufferView(kRootParamMaterialOrParams, fillColorResource_->GetGPUVirtualAddress());
		commandList->DrawIndexedInstanced(fillIndexCount_, 1, 0, 0, 0);
	}

	// 2. ワイヤーフレームライン描画
	wireframeRenderer_->SetupCommonRenderState(depthEnable_, blendMode_);

	// 頂点バッファ・インデックスバッファをセット
	commandList->IASetVertexBuffers(0, 1, &vertexBufferView_);
	commandList->IASetIndexBuffer(&indexBufferView_);
	// VS t0: InstanceData (StructuredBuffer)
	commandList->SetGraphicsRootShaderResourceView(kRootParamInstanceData, instanceBuffer_->GetGPUVirtualAddress());
	// PS b0: Material (Color + Fog)
	commandList->SetGraphicsRootConstantBufferView(kRootParamMaterialOrParams, colorResource_->GetGPUVirtualAddress());
	// 描画実行（単体時はinstanceCount_=1、インスタンシング時はN個を一括描画）
	commandList->DrawIndexedInstanced(activeIndices, instanceCount_, 0, 0, 0);
}
void WireframeObject::SetColor(const Vector4& color) {
	if (materialData_)
	{
		materialData_->color = color;
	}
}
void WireframeObject::SetFillColor(const Vector4& color) {
	if (fillMaterialData_)
	{
		fillMaterialData_->color = color;
	}
}
void WireframeObject::SetFog(float fogNear, float fogFar) {
	if (materialData_)
	{
		materialData_->fogNear = fogNear;
		materialData_->fogFar = fogFar;
	}
	if (fillMaterialData_)
	{
		fillMaterialData_->fogNear = fogNear;
		fillMaterialData_->fogFar = fogFar;
	}
}
void WireframeObject::CreateMeshBuffers(const std::vector<Vector4>& vertices, const std::vector<uint32_t>& indices, const std::vector<uint32_t>& fillIndices) {
	if (mappedVertexData_ && vertexBuffer_) {
		vertexBuffer_->Unmap(0, nullptr);
		mappedVertexData_ = nullptr;
		maxVertexCount_ = 0;
	}

	auto dxCommon = DirectXCommon::GetInstance();
	// --- 頂点バッファ作成 ---
	size_t vertexBufferSize = sizeof(Vector4) * vertices.size();
	vertexBuffer_ = dxCommon->CreateBufferResource(vertexBufferSize);
	vertexBufferView_.BufferLocation = vertexBuffer_->GetGPUVirtualAddress();
	vertexBufferView_.SizeInBytes = static_cast<UINT>(vertexBufferSize);
	vertexBufferView_.StrideInBytes = sizeof(Vector4);
	Vector4* vertexData = nullptr;
	vertexBuffer_->Map(0, nullptr, reinterpret_cast<void**>(&vertexData));
	std::memcpy(vertexData, vertices.data(), vertexBufferSize);
	// --- インデックスバッファ作成 ---
	size_t indexBufferSize = sizeof(uint32_t) * indices.size();
	indexBuffer_ = dxCommon->CreateBufferResource(indexBufferSize);
	indexBufferView_.BufferLocation = indexBuffer_->GetGPUVirtualAddress();
	indexBufferView_.SizeInBytes = static_cast<UINT>(indexBufferSize);
	indexBufferView_.Format = DXGI_FORMAT_R32_UINT;
	uint32_t* indexData = nullptr;
	indexBuffer_->Map(0, nullptr, reinterpret_cast<void**>(&indexData));
	std::memcpy(indexData, indices.data(), indexBufferSize);
	indexCount_ = static_cast<uint32_t>(indices.size());

	// --- 面（三角形）インデックスバッファ作成（指定がある場合） ---
	if (!fillIndices.empty()) {
		size_t fillIndexBufferSize = sizeof(uint32_t) * fillIndices.size();
		fillIndexBuffer_ = dxCommon->CreateBufferResource(fillIndexBufferSize);
		fillIndexBufferView_.BufferLocation = fillIndexBuffer_->GetGPUVirtualAddress();
		fillIndexBufferView_.SizeInBytes = static_cast<UINT>(fillIndexBufferSize);
		fillIndexBufferView_.Format = DXGI_FORMAT_R32_UINT;
		uint32_t* fillIndexData = nullptr;
		fillIndexBuffer_->Map(0, nullptr, reinterpret_cast<void**>(&fillIndexData));
		std::memcpy(fillIndexData, fillIndices.data(), fillIndexBufferSize);
		fillIndexBuffer_->Unmap(0, nullptr);
		fillIndexCount_ = static_cast<uint32_t>(fillIndices.size());
	} else {
		fillIndexBuffer_.Reset();
		fillIndexBufferView_ = {};
		fillIndexCount_ = 0;
	}
}

void WireframeObject::CreateDynamicLineMesh(uint32_t maxLines) {
	if (mappedVertexData_ && vertexBuffer_) {
		vertexBuffer_->Unmap(0, nullptr);
		mappedVertexData_ = nullptr;
	}

	maxVertexCount_ = maxLines * 2;
	auto dxCommon = DirectXCommon::GetInstance();

	// 頂点バッファ作成 (Uploadヒープで常時マップ可能)
	size_t vertexBufferSize = sizeof(Vector4) * maxVertexCount_;
	vertexBuffer_ = dxCommon->CreateBufferResource(vertexBufferSize);
	vertexBufferView_.BufferLocation = vertexBuffer_->GetGPUVirtualAddress();
	vertexBufferView_.SizeInBytes = static_cast<UINT>(vertexBufferSize);
	vertexBufferView_.StrideInBytes = sizeof(Vector4);

	vertexBuffer_->Map(0, nullptr, reinterpret_cast<void**>(&mappedVertexData_));

	// インデックスバッファ作成 (0, 1, 2, 3, 4, 5, ...)
	std::vector<uint32_t> indices(maxVertexCount_);
	for (uint32_t i = 0; i < maxVertexCount_; ++i) {
		indices[i] = i;
	}
	size_t indexBufferSize = sizeof(uint32_t) * indices.size();
	indexBuffer_ = dxCommon->CreateBufferResource(indexBufferSize);
	indexBufferView_.BufferLocation = indexBuffer_->GetGPUVirtualAddress();
	indexBufferView_.SizeInBytes = static_cast<UINT>(indexBufferSize);
	indexBufferView_.Format = DXGI_FORMAT_R32_UINT;
	uint32_t* indexData = nullptr;
	indexBuffer_->Map(0, nullptr, reinterpret_cast<void**>(&indexData));
	std::memcpy(indexData, indices.data(), indexBufferSize);
	indexBuffer_->Unmap(0, nullptr);

	indexCount_ = 0; // 初期状態では描画ライン0
}

void WireframeObject::UpdateDynamicLines(const std::vector<std::pair<Vector3, Vector3>>& lines) {
	if (!mappedVertexData_ || maxVertexCount_ == 0) {
		return;
	}

	uint32_t lineCount = (std::min)(static_cast<uint32_t>(lines.size()), maxVertexCount_ / 2);
	for (uint32_t i = 0; i < lineCount; ++i) {
		mappedVertexData_[i * 2 + 0] = {lines[i].first.x, lines[i].first.y, lines[i].first.z, 1.0f};
		mappedVertexData_[i * 2 + 1] = {lines[i].second.x, lines[i].second.y, lines[i].second.z, 1.0f};
	}
	indexCount_ = lineCount * 2;
}

void WireframeObject::CreateInstanceBuffer(uint32_t maxInstances) {
	if (mappedInstanceData_ && instanceBuffer_) {
		instanceBuffer_->Unmap(0, nullptr);
		mappedInstanceData_ = nullptr;
	}

	maxInstanceCount_ = (std::max)(1u, maxInstances);
	auto dxCommon = DirectXCommon::GetInstance();
	size_t bufferSize = sizeof(InstanceData) * maxInstanceCount_;
	instanceBuffer_ = dxCommon->CreateBufferResource(bufferSize);
	instanceBuffer_->Map(0, nullptr, reinterpret_cast<void**>(&mappedInstanceData_));

	if (mappedInstanceData_) {
		for (uint32_t i = 0; i < maxInstanceCount_; ++i) {
			mappedInstanceData_[i].WVP = MakeIdentityMatrix();
			mappedInstanceData_[i].color = {1.0f, 1.0f, 1.0f, 1.0f};
		}
	}

	isInstanced_ = true;
	instanceCount_ = 0;
}

void WireframeObject::UpdateInstances(const std::vector<InstanceData>& instances) {
	if (!mappedInstanceData_ || maxInstanceCount_ == 0) {
		return;
	}

	uint32_t count = (std::min)(static_cast<uint32_t>(instances.size()), maxInstanceCount_);
	if (count > 0) {
		std::memcpy(mappedInstanceData_, instances.data(), sizeof(InstanceData) * count);
	}
	instanceCount_ = count;
}

// ------------------------------------------------------------
// 斜線なし Cube の生成（12本のエッジ）
// ------------------------------------------------------------

void WireframeObject::CreateBox(const Vector3& size) {
	float hx = size.x * 0.5f;
	float hy = size.y * 0.5f;
	float hz = size.z * 0.5f;

	// 8つの角の頂点座標
	std::vector<Vector4> vertices = {
		{-hx, -hy, -hz, 1.0f}, // 0
		{-hx, hy, -hz, 1.0f},  // 1
		{hx, hy, -hz, 1.0f},   // 2
		{hx, -hy, -hz, 1.0f},  // 3
		{-hx, -hy, hz, 1.0f},  // 4
		{-hx, hy, hz, 1.0f},   // 5
		{hx, hy, hz, 1.0f},    // 6
		{hx, -hy, hz, 1.0f},   // 7
	};

	// 12本の辺を結ぶ（24個のインデックス）
	std::vector<uint32_t> indices = {
		0, 1, 1, 2, 2, 3, 3, 0, // 手前の4辺
		4, 5, 5, 6, 6, 7, 7, 4, // 奥の4辺
		0, 4, 1, 5, 2, 6, 3, 7, // 手前と奥をつなぐ4辺
	};

	// 6面（12三角形 = 36インデックス）
	std::vector<uint32_t> fillIndices = {
		0, 1, 2,  0, 2, 3, // 手前 (-Z)
		4, 6, 5,  4, 7, 6, // 奥 (+Z)
		4, 5, 1,  4, 1, 0, // 左 (-X)
		3, 2, 6,  3, 6, 7, // 右 (+X)
		1, 5, 6,  1, 6, 2, // 上 (+Y)
		4, 0, 3,  4, 3, 7, // 下 (-Y)
	};

	CreateMeshBuffers(vertices, indices, fillIndices);
}


// ------------------------------------------------------------
// Grid（床の格子ライン）の生成
// ------------------------------------------------------------
void WireframeObject::CreateGrid(float size, uint32_t divisions) {
	CreateGrid(size, size, divisions, divisions);
}

void WireframeObject::CreateGrid(float sizeX, float sizeZ, uint32_t divisionsX, uint32_t divisionsZ) {
	std::vector<Vector4> vertices;
	std::vector<uint32_t> indices;
	float halfX = sizeX * 0.5f;
	float halfZ = sizeZ * 0.5f;
	float stepX = sizeX / static_cast<float>(divisionsX);
	float stepZ = sizeZ / static_cast<float>(divisionsZ);
	uint32_t currentIndex = 0;

	// X軸に平行なライン（横線）
	for (uint32_t i = 0; i <= divisionsZ; ++i)
	{
		float z = -halfZ + i * stepZ;
		vertices.push_back({-halfX, 0.0f, z, 1.0f});
		vertices.push_back({halfX, 0.0f, z, 1.0f});
		indices.push_back(currentIndex++);
		indices.push_back(currentIndex++);
	}
	// Z軸に平行なライン（縦線・奥行き方向）
	for (uint32_t i = 0; i <= divisionsX; ++i)
	{
		float x = -halfX + i * stepX;
		vertices.push_back({x, 0.0f, -halfZ, 1.0f});
		vertices.push_back({x, 0.0f, halfZ, 1.0f});
		indices.push_back(currentIndex++);
		indices.push_back(currentIndex++);
	}
	CreateMeshBuffers(vertices, indices);
}
// ------------------------------------------------------------
// Sphere（XYZ各軸の3つの円リングによるワイヤーフレーム）の生成
// ------------------------------------------------------------
void WireframeObject::CreateSphere(float radius, uint32_t subdivision) {
	std::vector<Vector4> vertices;
	std::vector<uint32_t> indices;
	float angleStep = 2.0f * std::numbers::pi_v<float> / static_cast<float>(subdivision);
	// 3平面（XY平面, XZ平面, YZ平面）に円リングを作成
	auto createCircle = [&](int planeType) {
		uint32_t baseIndex = static_cast<uint32_t>(vertices.size());
		for (uint32_t i = 0; i < subdivision; ++i)
		{
			float angle = i * angleStep;
			float c = std::cos(angle) * radius;
			float s = std::sin(angle) * radius;
			if (planeType == 0)
			{ // XY平面
				vertices.push_back({c, s, 0.0f, 1.0f});
			} else if (planeType == 1)
			{ // XZ平面
				vertices.push_back({c, 0.0f, s, 1.0f});
			} else
			{ // YZ平面
				vertices.push_back({0.0f, c, s, 1.0f});
			}
			uint32_t nextIndex = (i + 1 == subdivision) ? baseIndex : baseIndex + i + 1;
			indices.push_back(baseIndex + i);
			indices.push_back(nextIndex);
		}
	};
	createCircle(0); // XY
	createCircle(1); // XZ
	createCircle(2); // YZ
	CreateMeshBuffers(vertices, indices);
}

void WireframeObject::CreateIcosahedron(float radius) {
	const float phi = (1.0f + std::sqrt(5.0f)) * 0.5f;
	const float invLen = 1.0f / std::sqrt(1.0f + phi * phi);
	const float a = radius * invLen;
	const float b = radius * phi * invLen;

	std::vector<Vector4> vertices = {
		{-a,  b, 0.0f, 1.0f}, // 0
		{ a,  b, 0.0f, 1.0f}, // 1
		{-a, -b, 0.0f, 1.0f}, // 2
		{ a, -b, 0.0f, 1.0f}, // 3

		{0.0f, -a,  b, 1.0f}, // 4
		{0.0f,  a,  b, 1.0f}, // 5
		{0.0f, -a, -b, 1.0f}, // 6
		{0.0f,  a, -b, 1.0f}, // 7

		{ b, 0.0f, -a, 1.0f}, // 8
		{ b, 0.0f,  a, 1.0f}, // 9
		{-b, 0.0f, -a, 1.0f}, // 10
		{-b, 0.0f,  a, 1.0f}  // 11
	};

	const float targetDistSq = (2.0f * a) * (2.0f * a);
	const float epsilon = targetDistSq * 0.15f;

	std::vector<uint32_t> indices;
	for (size_t i = 0; i < vertices.size(); ++i) {
		for (size_t j = i + 1; j < vertices.size(); ++j) {
			float dx = vertices[i].x - vertices[j].x;
			float dy = vertices[i].y - vertices[j].y;
			float dz = vertices[i].z - vertices[j].z;
			float distSq = dx * dx + dy * dy + dz * dz;
			if (std::abs(distSq - targetDistSq) < epsilon) {
				indices.push_back(static_cast<uint32_t>(i));
				indices.push_back(static_cast<uint32_t>(j));
			}
		}
	}

	// 20面の三角形（3頂点すべての辺長が targetDistSq と一致する組）
	auto isEdge = [&](size_t u, size_t v) {
		float dx = vertices[u].x - vertices[v].x;
		float dy = vertices[u].y - vertices[v].y;
		float dz = vertices[u].z - vertices[v].z;
		float distSq = dx * dx + dy * dy + dz * dz;
		return std::abs(distSq - targetDistSq) < epsilon;
	};
	std::vector<uint32_t> fillIndices;
	fillIndices.reserve(60);
	for (size_t i = 0; i < vertices.size(); ++i) {
		for (size_t j = i + 1; j < vertices.size(); ++j) {
			if (!isEdge(i, j)) continue;
			for (size_t k = j + 1; k < vertices.size(); ++k) {
				if (isEdge(i, k) && isEdge(j, k)) {
					fillIndices.push_back(static_cast<uint32_t>(i));
					fillIndices.push_back(static_cast<uint32_t>(j));
					fillIndices.push_back(static_cast<uint32_t>(k));
				}
			}
		}
	}

	CreateMeshBuffers(vertices, indices, fillIndices);
}

void WireframeObject::CreateDodecahedron(float radius) {
	const float phi = (1.0f + std::sqrt(5.0f)) * 0.5f;
	const float invPhi = 1.0f / phi;
	const float invSqrt3 = 1.0f / std::sqrt(3.0f);
	const float a = radius * invSqrt3;
	const float b = radius * invPhi * invSqrt3;
	const float c = radius * phi * invSqrt3;

	std::vector<Vector4> vertices;
	vertices.reserve(20);

	for (float x : {-a, a}) {
		for (float y : {-a, a}) {
			for (float z : {-a, a}) {
				vertices.push_back({x, y, z, 1.0f});
			}
		}
	}
	for (float y : {-b, b}) {
		for (float z : {-c, c}) {
			vertices.push_back({0.0f, y, z, 1.0f});
		}
	}
	for (float x : {-b, b}) {
		for (float y : {-c, c}) {
			vertices.push_back({x, y, 0.0f, 1.0f});
		}
	}
	for (float x : {-c, c}) {
		for (float z : {-b, b}) {
			vertices.push_back({x, 0.0f, z, 1.0f});
		}
	}

	const float edgeLen = 2.0f * b;
	const float targetDistSq = edgeLen * edgeLen;
	const float epsilon = targetDistSq * 0.15f;

	std::vector<uint32_t> indices;
	for (size_t i = 0; i < vertices.size(); ++i) {
		for (size_t j = i + 1; j < vertices.size(); ++j) {
			float dx = vertices[i].x - vertices[j].x;
			float dy = vertices[i].y - vertices[j].y;
			float dz = vertices[i].z - vertices[j].z;
			float distSq = dx * dx + dy * dy + dz * dz;
			if (std::abs(distSq - targetDistSq) < epsilon) {
				indices.push_back(static_cast<uint32_t>(i));
				indices.push_back(static_cast<uint32_t>(j));
			}
		}
	}

	// 12面の正五角形をファン分割（12面 × 3三角形 = 36三角形）
	// 正十二面体の面法線方向は正二十面体の12頂点方向と一致する
	std::vector<Vector3> faceNormals = {
		{-1.0f,  phi, 0.0f}, { 1.0f,  phi, 0.0f}, {-1.0f, -phi, 0.0f}, { 1.0f, -phi, 0.0f},
		{ 0.0f, -1.0f,  phi}, { 0.0f,  1.0f,  phi}, { 0.0f, -1.0f, -phi}, { 0.0f,  1.0f, -phi},
		{ phi, 0.0f, -1.0f}, { phi, 0.0f,  1.0f}, {-phi, 0.0f, -1.0f}, {-phi, 0.0f,  1.0f}
	};
	std::vector<uint32_t> fillIndices;
	fillIndices.reserve(108);
	for (const auto& rawN : faceNormals) {
		Vector3 n = Normalize(rawN);
		// 内積が最大となる上位5頂点を抽出
		std::vector<std::pair<float, uint32_t>> dots;
		dots.reserve(vertices.size());
		for (uint32_t vi = 0; vi < static_cast<uint32_t>(vertices.size()); ++vi) {
			float d = vertices[vi].x * n.x + vertices[vi].y * n.y + vertices[vi].z * n.z;
			dots.push_back({d, vi});
		}
		std::partial_sort(dots.begin(), dots.begin() + 5, dots.end(),
			[](const auto& lhs, const auto& rhs) { return lhs.first > rhs.first; });

		// 5頂点を面上の角度順にソート
		Vector3 refUp = (std::abs(n.y) < 0.9f) ? Vector3{0.0f, 1.0f, 0.0f} : Vector3{1.0f, 0.0f, 0.0f};
		Vector3 tangent = Normalize(Cross(refUp, n));
		Vector3 bitangent = Cross(n, tangent);

		std::vector<std::pair<float, uint32_t>> ring;
		ring.reserve(5);
		for (int k = 0; k < 5; ++k) {
			uint32_t vi = dots[k].second;
			float x = vertices[vi].x * tangent.x + vertices[vi].y * tangent.y + vertices[vi].z * tangent.z;
			float y = vertices[vi].x * bitangent.x + vertices[vi].y * bitangent.y + vertices[vi].z * bitangent.z;
			ring.push_back({std::atan2(y, x), vi});
		}
		std::sort(ring.begin(), ring.end(),
			[](const auto& lhs, const auto& rhs) { return lhs.first < rhs.first; });

		for (int k = 1; k + 1 < 5; ++k) {
			fillIndices.push_back(ring[0].second);
			fillIndices.push_back(ring[k].second);
			fillIndices.push_back(ring[k + 1].second);
		}
	}

	CreateMeshBuffers(vertices, indices, fillIndices);
}

void WireframeObject::CreateOctahedron(float radius) {
	std::vector<Vector4> vertices = {
		{ radius,    0.0f,    0.0f, 1.0f},
		{-radius,    0.0f,    0.0f, 1.0f},
		{   0.0f,  radius,    0.0f, 1.0f},
		{   0.0f, -radius,    0.0f, 1.0f},
		{   0.0f,    0.0f,  radius, 1.0f},
		{   0.0f,    0.0f, -radius, 1.0f}
	};

	std::vector<uint32_t> indices = {
		0, 2,  2, 1,  1, 3,  3, 0, // XY
		0, 4,  4, 1,  1, 5,  5, 0, // XZ
		2, 4,  4, 3,  3, 5,  5, 2  // YZ
	};

	// 8面の三角形（24インデックス）
	std::vector<uint32_t> fillIndices = {
		2, 0, 4,  2, 4, 1,  2, 1, 5,  2, 5, 0, // 上半分
		3, 4, 0,  3, 1, 4,  3, 5, 1,  3, 0, 5  // 下半分
	};

	CreateMeshBuffers(vertices, indices, fillIndices);
}

void WireframeObject::CreateRing(float radius, uint32_t subdivision, int axis) {
	std::vector<Vector4> vertices;
	std::vector<uint32_t> indices;
	vertices.reserve(subdivision);
	indices.reserve(subdivision * 2);

	float angleStep = 2.0f * std::numbers::pi_v<float> / static_cast<float>(subdivision);
	for (uint32_t i = 0; i < subdivision; ++i) {
		float angle = i * angleStep;
		float c = std::cos(angle) * radius;
		float s = std::sin(angle) * radius;

		if (axis == 0) {
			vertices.push_back({c, s, 0.0f, 1.0f});
		} else if (axis == 1) {
			vertices.push_back({0.0f, c, s, 1.0f});
		} else {
			vertices.push_back({c, 0.0f, s, 1.0f});
		}

		uint32_t next = (i + 1 == subdivision) ? 0 : i + 1;
		indices.push_back(i);
		indices.push_back(next);
	}

	CreateMeshBuffers(vertices, indices);
}

void WireframeObject::CreateCustomMesh(const std::vector<Vector4>& vertices, const std::vector<uint32_t>& indices) {
	CreateMeshBuffers(vertices, indices);
}

void WireframeObject::CreateCustomMesh(const std::vector<Vector4>& vertices, const std::vector<uint32_t>& lineIndices, const std::vector<uint32_t>& fillIndices) {
	CreateMeshBuffers(vertices, lineIndices, fillIndices);
}

} // namespace MyEngine

#pragma once

#include <array>
#include <cstdint>
#include <d3d12.h>
#include <span>
#include <utility>
#include <vector>
#include <wrl.h>

#include <Matrix4x4.h>
#include "ModelData.h"
#include "Skelton.h"

// 1頂点が影響を受ける最大ジョイント数
const uint32_t kNumMaxInfluence = 4;

// 頂点ごとのボーン影響データ（スロット1の頂点バッファ用）
struct VertexInfluence {
	std::array<float, kNumMaxInfluence> weights;
	std::array<int32_t, kNumMaxInfluence> jointIndices;
};

// GPUに送るジョイントごとの変換行列（StructuredBuffer用）
struct WellForGPU {
	Matrix4x4 skeletonSpaceMatrix;                 // 位置用
	Matrix4x4 skeletonSpaceInverseTransposeMatrix; // 法線用
};

struct SkinCluster {
	std::vector<Matrix4x4> inverseBindPoseMatrices;

	Microsoft::WRL::ComPtr<ID3D12Resource> influenceResource;
	D3D12_VERTEX_BUFFER_VIEW influenceBufferView{};
	std::span<VertexInfluence> mappedInfluence;

	Microsoft::WRL::ComPtr<ID3D12Resource> paletteResource;
	std::span<WellForGPU> mappedPalette;
	std::pair<D3D12_CPU_DESCRIPTOR_HANDLE, D3D12_GPU_DESCRIPTOR_HANDLE> paletteSrvHandle{};
	uint32_t paletteSrvIndex = 0;
};

/// <summary>
/// SkinCluster を生成する（DirectXCommon / ShaderResourceViewManager を内部で使用）
/// </summary>
SkinCluster CreateSkinCluster(const SkeltonData& skeltonData, const ModelData& modelData);

/// <summary>
/// SkeltonData の現在姿勢から SkinCluster の MatrixPalette を更新する
/// </summary>
void UpdateSkinCluster(SkinCluster& skinCluster, const SkeltonData& skeltonData);

#include "SkinCluster.h"

#include "DirectXCommon.h"
#include "MathUtility.h"
#include "ShaderResourceViewManager.h"

#include <algorithm>
#include <cassert>
#include <cstring>

using namespace MathUtility;

SkinCluster CreateSkinCluster(const SkeltonData& skeltonData, const ModelData& modelData) {
	SkinCluster skinCluster;

	auto* dxCommon = DirectXCommon::GetInstance();
	auto* srvManager = ShaderResourceViewManager::GetInstance();

	// 1. palette 用の Resource を確保
	skinCluster.paletteResource = dxCommon->CreateBufferResource(sizeof(WellForGPU) * skeltonData.joints.size());
	WellForGPU* mappedPalette = nullptr;
	skinCluster.paletteResource->Map(0, nullptr, reinterpret_cast<void**>(&mappedPalette));
	skinCluster.mappedPalette = {mappedPalette, skeltonData.joints.size()};

	// 2. palette 用の SRV を作成（StructuredBuffer）
	skinCluster.paletteSrvIndex = srvManager->Allocate();
	srvManager->CreateSRVforStructureBuffer(
		skinCluster.paletteSrvIndex,
		skinCluster.paletteResource.Get(),
		static_cast<UINT>(skeltonData.joints.size()),
		sizeof(WellForGPU));
	skinCluster.paletteSrvHandle.first = srvManager->GetCPUDescriptorHandle(skinCluster.paletteSrvIndex);
	skinCluster.paletteSrvHandle.second = srvManager->GetGPUDescriptorHandle(skinCluster.paletteSrvIndex);

	// 3. influence 用の Resource を確保
	skinCluster.influenceResource = dxCommon->CreateBufferResource(sizeof(VertexInfluence) * modelData.vertices.size());
	VertexInfluence* mappedInfluence = nullptr;
	skinCluster.influenceResource->Map(0, nullptr, reinterpret_cast<void**>(&mappedInfluence));
	std::memset(mappedInfluence, 0, sizeof(VertexInfluence) * modelData.vertices.size()); // 0埋めして Weight を0にしておく
	skinCluster.mappedInfluence = {mappedInfluence, modelData.vertices.size()};

	// 4. Influence 用の VBV を作成
	skinCluster.influenceBufferView.BufferLocation = skinCluster.influenceResource->GetGPUVirtualAddress();
	skinCluster.influenceBufferView.SizeInBytes = static_cast<UINT>(sizeof(VertexInfluence) * modelData.vertices.size());
	skinCluster.influenceBufferView.StrideInBytes = sizeof(VertexInfluence);

	// 5. InverseBindPoseMatrix の保存領域を作成して単位行列で初期化
	skinCluster.inverseBindPoseMatrices.resize(skeltonData.joints.size());
	std::generate(skinCluster.inverseBindPoseMatrices.begin(), skinCluster.inverseBindPoseMatrices.end(), MakeIdentityMatrix);

	// 6. ModelData の SkinCluster 情報を解析して Influence の中身を埋める
	for (const auto& jointWeight : modelData.skinClusterData) {
		auto it = skeltonData.jointMap.find(jointWeight.first);
		if (it == skeltonData.jointMap.end()) {
			continue;
		}

		// (*it).second が該当する Joint の Index
		skinCluster.inverseBindPoseMatrices[it->second] = jointWeight.second.inverseBindMatrix;

		for (const auto& vertexWeight : jointWeight.second.vertexWeights) {
			auto& currentInfluence = skinCluster.mappedInfluence[vertexWeight.vertexIndex];
			for (uint32_t index = 0; index < kNumMaxInfluence; ++index) {
				if (currentInfluence.weights[index] == 0.0f) {
					currentInfluence.weights[index] = vertexWeight.weight;
					currentInfluence.jointIndices[index] = it->second;
					break;
				}
			}
		}
	}

	return skinCluster;
}

void UpdateSkinCluster(SkinCluster& skinCluster, const SkeltonData& skeltonData) {
	for (size_t jointIndex = 0; jointIndex < skeltonData.joints.size(); ++jointIndex) {
		assert(jointIndex < skinCluster.inverseBindPoseMatrices.size());
		skinCluster.mappedPalette[jointIndex].skeletonSpaceMatrix =
			skinCluster.inverseBindPoseMatrices[jointIndex] * skeltonData.joints[jointIndex].skeltonSpaceMatrix;
		skinCluster.mappedPalette[jointIndex].skeletonSpaceInverseTransposeMatrix =
			MakeTransposeMatrix(MakeInverseMatrix(skinCluster.mappedPalette[jointIndex].skeletonSpaceMatrix));
	}
}

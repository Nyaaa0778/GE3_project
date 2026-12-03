#include "PrimitiveRenderer.h"
#include "DirectXCommon.h"
#include "PipelineStateCache.h"

#include <cassert>
#include <d3d12.h>

namespace MyEngine {

std::unique_ptr<PrimitiveRenderer> PrimitiveRenderer::instance = nullptr;

PrimitiveRenderer* PrimitiveRenderer::GetInstance() {
	if (instance == nullptr) {
		instance = std::make_unique<PrimitiveRenderer>();
	}
	return instance.get();
}

void PrimitiveRenderer::Finalize() { instance.reset(); }

void PrimitiveRenderer::Initialize(DirectXCommon* dxCommon) {
	dxCommon_ = dxCommon;

	// シェーダコンパイル
	vsBlob_ = dxCommon_->CompileShader(L"resources/shaders/primitive/Primitive.VS.hlsl", L"vs_6_0");
	psBlob_ = dxCommon_->CompileShader(L"resources/shaders/primitive/Primitive.PS.hlsl", L"ps_6_0");
}

void PrimitiveRenderer::SetupCommonRenderState(BlendMode blendMode, bool isSolid) {
	auto* psoCache = PipelineStateCache::GetInstance();

	// 描画キーの構築
	PipelineDescKey key{};
	key.vsBlob = vsBlob_.Get();
	key.psBlob = psBlob_.Get();
	key.inputLayout = InputLayoutType::kPositionTexcoordNormal;
	key.blendMode = blendMode;
	key.cullMode = isSolid ? D3D12_CULL_MODE_BACK : D3D12_CULL_MODE_NONE;
	key.fillMode = D3D12_FILL_MODE_SOLID;
	key.depthEnable = true;
	key.depthWrite = isSolid;
	key.depthFunc = D3D12_COMPARISON_FUNC_LESS_EQUAL;
	key.topologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;

	// キャッシュから PSO を取得
	ID3D12PipelineState* pso = psoCache->GetOrCreate(key);

	auto commandList = dxCommon_->GetCommandList();
	psoCache->SetGraphicsRootSignature(commandList, psoCache->GetCommonRootSignature());
	psoCache->SetGraphicsPipelineState(commandList, pso);
	commandList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
}

PrimitiveRenderer::SharedGeometry* PrimitiveRenderer::GetSharedGeometry(const std::string& name) {
	auto it = sharedGeometries_.find(name);
	if (it != sharedGeometries_.end()) {
		return &it->second;
	}
	return nullptr;
}

void PrimitiveRenderer::SetSharedGeometry(const std::string& name, const SharedGeometry& geometry) {
	sharedGeometries_[name] = geometry;
}

} // namespace MyEngine

#include "Model.h"
#include "DirectXCommon.h"
#include "MathUtility.h"
#include "ModelCommon.h"
#include "TextureManager.h"
#include <RootParameter.h>

#include <cassert>
#include <fstream>
#include <sstream>

#include <assimp/Importer.hpp>
//#include <assimp/scene.h>
#include <assimp/postprocess.h>

using namespace MathUtility;

/// <summary>
/// 初期化
/// </summary>
void Model::Initialize(const std::string& directoryPath,
					   const std::string& filename) {

	modelCommon_ = ModelCommon::GetInstance();

	LoadModelFile(directoryPath, filename);

	//.objの参照しているテクスチャファイルを読み込む
	TextureManager::GetInstance()->LoadTexture(
		modelData_.material.textureFilePath);
	// 読み込んだテクスチャの番号を取得
	modelData_.material.textureIndex =
		TextureManager::GetInstance()->GetTextureIndexByFilePath(
			modelData_.material.textureFilePath);

	// 頂点データの作成
	CreateVertexData();
	// インデックスデータの作成
	CreateIndexData();
	// マテリアルデータの作成
	CreateMaterialData();
}

/// <summary>
/// 描画
/// </summary>
void Model::Draw() {
	assert(modelCommon_->GetDxCommon());
	assert(modelCommon_->GetDxCommon()->GetCommandList());

	assert(!modelData_.material.textureFilePath.empty());
	auto h = TextureManager::GetInstance()->GetSrvHandleGPU(
		modelData_.material.textureFilePath);
	assert(h.ptr != 0);

	// vertexBufferViewを設定
	modelCommon_->GetDxCommon()->GetCommandList()->IASetVertexBuffers(
		0, 1, &vertexBufferView_);
	// indexBufferViewを設定
	modelCommon_->GetDxCommon()->GetCommandList()->IASetIndexBuffer(
		&indexBufferView_);

	// マテリアルのCBufferの場所を設定
	modelCommon_->GetDxCommon()
		->GetCommandList()
		->SetGraphicsRootConstantBufferView(
			kRootParamMaterialOrParams, materialBuffer_->GetGPUVirtualAddress());

	// SRVのDescriptorTableの先頭を設定
	modelCommon_->GetDxCommon()->GetCommandList()->SetGraphicsRootDescriptorTable(
		kRootParamMainTexture, TextureManager::GetInstance()->GetSrvHandleGPU(
			modelData_.material.textureFilePath));

	// 描画（インデックス描画）
	modelCommon_->GetDxCommon()->GetCommandList()->DrawIndexedInstanced(
		static_cast<UINT>(modelData_.indices.size()), 1, 0, 0, 0);
}

//================================================================================
// ファイル読み込む（.mtl / .obj）
//================================================================================

/// <summary>
/// .mtlファイルを読む
/// </summary>
/// <param
/// name="directoryPath">.mtlファイルが置いてあるディレクトリのパス</param>
/// <param name="filename">読み込みたい.mtlファイル名</param>
/// <returns>ファイルから読み込んだマテリアル情報</returns>
MaterialData
Model::LoadMaterialTemplateFile(const std::string& directoryPath,
								const std::string& filename) {
	// 構築するMaterialData
	MaterialData materialData;
	// ファイルから読んだ1行を格納するもの
	std::string line;
	// ファイルを開く
	std::ifstream file(directoryPath + "/" + filename);
	assert(file.is_open());

	while (std::getline(file, line))
	{
		std::string identifier;
		std::stringstream s(line);
		s >> identifier;

		if (identifier == "map_Kd")
		{
			std::string textureFilename;
			s >> textureFilename;
			// 凍結してファイルパスにする
			materialData.textureFilePath = directoryPath + "/" + textureFilename;
		}
	}

	return materialData;
}

/// <summary>
/// .objファイルを読み込む
/// </summary>
/// <param
/// name="directoryPath">.objファイルが置いてあるディレクトリのパス</param>
/// <param name="filename">読み込む .obj ファイル名</param>
void Model::LoadModelFile(const std::string& directoryPath,
						  const std::string& filename) {
	Assimp::Importer importer;
	std::string filePath = directoryPath + "/" + filename;
	const aiScene* scene = importer.ReadFile(filePath.c_str(), aiProcess_FlipWindingOrder | aiProcess_FlipUVs);
	if (!scene || !scene->HasMeshes())
	{
		OutputDebugStringA(("FAILED: " + filename + "\n").c_str());
		assert(false);
	}

	for (uint32_t meshIndex = 0; meshIndex < scene->mNumMeshes; ++meshIndex)
	{
		aiMesh* mesh = scene->mMeshes[meshIndex];
		assert(mesh->HasNormals()); // 法線がないメッシュは非対応
		assert(mesh->HasTextureCoords(0)); // Texcoord がないメッシュは非対応

		// 複数メッシュ対応のための頂点オフセット
		uint32_t vertexOffset = static_cast<uint32_t>(modelData_.vertices.size());
		modelData_.vertices.resize(vertexOffset + mesh->mNumVertices);

		// 頂点データの解析
		for (uint32_t vertexIndex = 0; vertexIndex < mesh->mNumVertices; ++vertexIndex)
		{
			aiVector3D& position = mesh->mVertices[vertexIndex];
			aiVector3D& normal = mesh->mNormals[vertexIndex];
			aiVector3D& texcoord = mesh->mTextureCoords[0][vertexIndex];

			VertexData& vertex = modelData_.vertices[vertexOffset + vertexIndex];
			vertex.position = {-position.x, position.y, position.z, 1.0f};
			vertex.normal = {-normal.x, normal.y, normal.z};
			vertex.texcoord = {texcoord.x, texcoord.y};
		}

		// インデックス(Face)の解析
		for (uint32_t faceIndex = 0; faceIndex < mesh->mNumFaces; ++faceIndex)
		{
			aiFace& face = mesh->mFaces[faceIndex];
			assert(face.mNumIndices == 3); // 三角形のみサポート

			for (uint32_t element = 0; element < face.mNumIndices; ++element)
			{
				uint32_t vertexIndex = face.mIndices[element];
				modelData_.indices.push_back(vertexOffset + vertexIndex);
			}
		}

		for (uint32_t boneIndex = 0; boneIndex < mesh->mNumBones; ++boneIndex)
		{
			aiBone* bone = mesh->mBones[boneIndex];
			std::string jointName = bone->mName.C_Str();
			JointWeightData& jointWeightData = modelData_.skinClusterData[jointName];

			aiMatrix4x4 bindPoseMatrixAssimp = bone->mOffsetMatrix.Inverse();

			aiVector3D scale;
			aiVector3D translate;
			aiQuaternion rotate;

			bindPoseMatrixAssimp.Decompose(scale, rotate, translate);
			Matrix4x4 bindPoseMatrix = MakeAffineMatrix({scale.x, scale.y, scale.z},
														Quaternion{rotate.x, -rotate.y, -rotate.z, rotate.w},
														{-translate.x, translate.y, translate.z});
			jointWeightData.inverseBindMatrix = MakeInverseMatrix(bindPoseMatrix);

			for (uint32_t weightIndex = 0; weightIndex < bone->mNumWeights; ++weightIndex)
			{
				jointWeightData.vertexWeights.push_back({bone->mWeights[weightIndex].mWeight, vertexOffset + bone->mWeights[weightIndex].mVertexId});
			}
		}
	}

	// マテリアルの解析
	for (uint32_t materialIndex = 0; materialIndex < scene->mNumMaterials; ++materialIndex)
	{
		aiMaterial* material = scene->mMaterials[materialIndex];

		if (material->GetTextureCount(aiTextureType_DIFFUSE) != 0)
		{
			aiString textureFilePath;
			material->GetTexture(aiTextureType_DIFFUSE, 0, &textureFilePath);
			modelData_.material.textureFilePath = directoryPath + "/" + textureFilePath.C_Str();
		}
	}

	modelData_.rootNode = ReadNode(scene->mRootNode);
}

Node Model::ReadNode(aiNode* node) {
	Node result;

	aiVector3D scale;
	aiVector3D translate;

	aiQuaternion rotate;

	node->mTransformation.Decompose(scale, rotate, translate); // assimp の行列から SRT を抽出する
	result.transform.scale = {scale.x, scale.y, scale.z};
	result.transform.rotation = {rotate.x, -rotate.y, -rotate.z, rotate.w}; // x 軸を反転、回転方向も逆なので軸を反転
	result.transform.translation = {-translate.x, translate.y, translate.z}; // x 軸を反転

	result.localMatrix = MakeAffineMatrix(result.transform.scale, result.transform.rotation, result.transform.translation);

	result.name = node->mName.C_Str(); // Node名を格納
	result.children.resize(node->mNumChildren); // 子どもの数だけ確保

	for (uint32_t childIndex = 0; childIndex < node->mNumChildren; ++childIndex)
	{
		// 再帰的に読んで階層構造を作る
		result.children[childIndex] = ReadNode(node->mChildren[childIndex]);
	}

	return result;
}

//================================================================================
// データ作成処理
//================================================================================

/// <summary>
/// 頂点データの作成
/// </summary>
void Model::CreateVertexData() {
	// vertexResourceを作成
	vertexBuffer_ = modelCommon_->GetDxCommon()->CreateBufferResource(
		sizeof(VertexData) * modelData_.vertices.size());

	// vertexBufferViewを作成
	vertexBufferView_.BufferLocation = vertexBuffer_->GetGPUVirtualAddress();
	vertexBufferView_.SizeInBytes =
		UINT(sizeof(VertexData) * modelData_.vertices.size());
	vertexBufferView_.StrideInBytes = sizeof(VertexData);

	// vertexResourceに頂点データを書き込む
	vertexBuffer_->Map(0, nullptr, reinterpret_cast<void**>(&vertexData_));
	std::memcpy(vertexData_, modelData_.vertices.data(),
				sizeof(VertexData) * modelData_.vertices.size());
}
/// <summary>
/// インデックスデータの作成
/// </summary>
void Model::CreateIndexData() {
	// indexResourceを作成
	indexBuffer_ = modelCommon_->GetDxCommon()->CreateBufferResource(
		sizeof(uint32_t) * modelData_.indices.size());

	// indexBufferViewを作成
	indexBufferView_.BufferLocation = indexBuffer_->GetGPUVirtualAddress();
	indexBufferView_.SizeInBytes =
		UINT(sizeof(uint32_t) * modelData_.indices.size());
	indexBufferView_.Format = DXGI_FORMAT_R32_UINT;

	// indexResourceにインデックスデータを書き込む
	indexBuffer_->Map(0, nullptr, reinterpret_cast<void**>(&indexData_));
	std::memcpy(indexData_, modelData_.indices.data(),
				sizeof(uint32_t) * modelData_.indices.size());
}
/// <summary>
/// マテリアルデータの作成
/// </summary>
void Model::CreateMaterialData() {
	// マテリアル用のリソースを作成
	materialBuffer_ =
		modelCommon_->GetDxCommon()->CreateBufferResource(sizeof(Material));

	// マテリアルにデータを書き込む
	materialBuffer_->Map(0, nullptr, reinterpret_cast<void**>(&materialData_));

	// マテリアルデータの初期値を書き込む
	materialData_->color = Vector4(1.0f, 1.0f, 1.0f, 1.0f);
	materialData_->lightingType = static_cast<int32_t>(LightingType::kNone);
	materialData_->uvTransform = MakeIdentityMatrix();
	materialData_->shininess = 70.0f;
	materialData_->environmentCoefficient = 0.0f;
	materialData_->dissolveThreshold = 0.0f;
	materialData_->dissolveEdgeWidth = 0.05f;
	materialData_->dissolveEdgeColor = Vector4(1.0f, 0.5f, 0.0f, 1.0f);
	materialData_->isDissolveEnabled = 0;
}
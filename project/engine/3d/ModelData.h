#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include <Matrix4x4.h>
#include <Vector2.h>
#include <Vector3.h>
#include <Vector4.h>
#include <Node.h>

// 頂点データ
struct VertexData {
	Vector4 position;
	Vector2 texcoord;
	Vector3 normal;
};

// マテリアルデータ
struct MaterialData {
	std::string textureFilePath;
	uint32_t textureIndex = 0;
};

// 頂点ごとのボーンウェイト情報
struct VertexWeightData {
	float weight;
	uint32_t vertexIndex;
};

// ジョイントごとのウェイト・逆バインドポーズ行列
struct JointWeightData {
	Matrix4x4 inverseBindMatrix;
	std::vector<VertexWeightData> vertexWeights;
};

// モデルデータ
struct ModelData {
	std::map<std::string, JointWeightData> skinClusterData;
	std::vector<VertexData> vertices;
	std::vector<uint32_t> indices;
	MaterialData material;
	Node rootNode;
};

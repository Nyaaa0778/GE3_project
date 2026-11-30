#include"SkinningObject3d.hlsli"

struct TransformationMatrix
{
    float32_t4x4 WVP;
    float32_t4x4 World;
    float32_t4x4 WorldInverseTranspose;

};
ConstantBuffer<TransformationMatrix> gTransformationMatrix : register(b0);

struct VertexShaderInput
{
    float32_t4 position : POSITION0;
    float32_t2 texcoord : TEXCOORD0;
    float32_t3 normal : NORMAL0;
    float32_t4 weight : WEIGHT0;
    int32_t4 index : INDEX0;
};

struct Well
{
    float32_t4x4 skeltonSpaceMatrix;
    float32_t4x4 skeltonSpaceInverseTransposeMatrix;
};
StructuredBuffer<Well> gMaterialPalette : register(t0);

struct Skinned
{
    float32_t4 position;
    float32_t3 normal;
};

Skinned Skinning(VertexShaderInput input)
{
    Skinned skinned;
    
    // 位置の変換
    skinned.position = mul(input.position, gMaterialPalette[input.index.x].skeltonSpaceMatrix) * input.weight.x;
    skinned.position += mul(input.position, gMaterialPalette[input.index.y].skeltonSpaceMatrix) * input.weight.y;
    skinned.position += mul(input.position, gMaterialPalette[input.index.z].skeltonSpaceMatrix) * input.weight.z;
    skinned.position += mul(input.position, gMaterialPalette[input.index.w].skeltonSpaceMatrix) * input.weight.w;
    skinned.position.w = 1.0f;
    
    // 法線の変換
    skinned.normal = mul(input.normal,
    (float32_t3x3) gMaterialPalette[input.index.x].skeltonSpaceInverseTransposeMatrix * input.weight.x);
    skinned.normal += mul(input.normal,
    (float32_t3x3) gMaterialPalette[input.index.y].skeltonSpaceInverseTransposeMatrix * input.weight.y);
    skinned.normal += mul(input.normal,
    (float32_t3x3) gMaterialPalette[input.index.z].skeltonSpaceInverseTransposeMatrix * input.weight.z);
    skinned.normal += mul(input.normal,
    (float32_t3x3) gMaterialPalette[input.index.w].skeltonSpaceInverseTransposeMatrix * input.weight.w);
    skinned.normal = normalize(skinned.normal);
    
    return skinned;
}

VertexShaderOutput main(VertexShaderInput input)
{
    VertexShaderOutput output;
    
    // Skinnning の計算を行って、Skinning 後の頂点情報を入手。ここでの頂点も SkeltonSpace
    Skinned skinned = Skinning(input);
    
    output.position = mul(skinned.position, gTransformationMatrix.WVP);
    output.worldPosition = mul(skinned.position, gTransformationMatrix.World).xyz;
    output.texcoord = input.texcoord;
    output.normal = normalize(mul(skinned.normal, (float32_t3x3) gTransformationMatrix.WorldInverseTranspose));
    
    return output;
}
struct Vertex
{
    float32_t4 position;
    float32_t2 texcood;
    float32_t3 normal;
};

struct VertexInfluence
{
    float32_t4 weight;
    int32_t4 index;
};

struct SkinningInfomation
{
    uint32_t numVertices;
};

// SkinningObject3d.VS.hlsl で作ったものと同じ Palette
StructuredBuffer<Well> gMatrixPalette : register(t0);

[numthreads(1024, 1, 1)]
void main( uint32_t3 DTid : SV_DispatchThreadID )
{
    
}
#pragma once
#include<wrl.h>

namespace MyEngine {

class D3DResourceLeakChecker {
public:
	/// <summary>
	/// デストラクタ
	/// </summary>
	~D3DResourceLeakChecker();

private:
	// namespace
	template <class InterfaceType>
	using ComPtr = Microsoft::WRL::ComPtr<InterfaceType>;
};

} // namespace MyEngine

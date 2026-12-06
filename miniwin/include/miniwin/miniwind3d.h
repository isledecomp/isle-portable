#pragma once

DEFINE_GUID(IID_IDirect3DMiniwin, 0xf8a97f2d, 0x9b3a, 0x4f1c, 0x9e, 0x8d, 0x6a, 0x5b, 0x4c, 0x3d, 0x2e, 0x1f);

enum class D3DLightingModel : DWORD {
	DirectX5 = 0,
	DirectX8 = 1,
};

enum class D3DRenderStyle : DWORD {
	Smooth = 0,
	Pixelated = 1,
};

struct IDirect3DMiniwin : virtual public IUnknown {
	virtual HRESULT RequestMSAA(DWORD msaaSamples) = 0;
	virtual DWORD GetMSAASamples() const = 0;
	virtual HRESULT RequestAnisotropic(float anisotropic) = 0;
	virtual float GetAnisotropic() const = 0;
	virtual HRESULT RequestLightingModel(D3DLightingModel lightingModel) = 0;
	virtual D3DLightingModel GetLightingModel() const = 0;
	virtual HRESULT RequestRenderStyle(D3DRenderStyle renderStyle) = 0;
	virtual D3DRenderStyle GetRenderStyle() const = 0;
	virtual HRESULT GetFrameRect(LPRECT lpRect) const = 0;
};

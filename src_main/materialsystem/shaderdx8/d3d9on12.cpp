// Keep Windows SDK Direct3D headers separate from the legacy D3DX headers.
#include <windows.h>
#include <d3d9on12.h>

IDirect3D9 *CreateShaderD3D()
{
	// A null D3D12 device lets the runtime use the adapter selected by CreateDevice.
	D3D9ON12_ARGS args = {};
	args.Enable9On12 = TRUE;
	return Direct3DCreate9On12( D3D_SDK_VERSION, &args, 1 );
}

bool VerifyD3D12Device( IDirect3DDevice9 *pDevice )
{
	// A successful CreateDevice alone can still mean native D3D9.
	IDirect3DDevice9On12 *pInterop = nullptr;
	if ( FAILED( pDevice->QueryInterface( IID_PPV_ARGS( &pInterop ) ) ) )
		return false;

	ID3D12Device *pD3D12 = nullptr;
	HRESULT hr = pInterop->GetD3D12Device( IID_PPV_ARGS( &pD3D12 ) );
	pInterop->Release();
	if ( FAILED( hr ) )
		return false;

	pD3D12->Release();
	return true;
}

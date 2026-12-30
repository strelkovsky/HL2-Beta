//====== Copyright © 1996-2006, Valve Corporation, All rights reserved. =======
//
// Purpose:
//
//=============================================================================

#include "wmi.h"

#define _WIN32_DCOM
#include <comdef.h>
#include <limits.h>
#include <Wbemidl.h>

# pragma comment(lib, "wbemuuid.lib")

int GetVidMemBytes( unsigned int nVendorID, unsigned int nDeviceID )
{
	static bool bBeenHere = false;
	static unsigned int s_nVendorID, s_nDeviceID;
	static int nBytes = 0;

	if ( bBeenHere && nVendorID == s_nVendorID && nDeviceID == s_nDeviceID )
		return nBytes;

	bBeenHere = true;
	s_nVendorID = nVendorID;
	s_nDeviceID = nDeviceID;
	nBytes = 0;

	// Initialize COM
	HRESULT hr = CoInitialize( NULL );
	const bool bUninitialize = SUCCEEDED( hr );
	if ( FAILED( hr ) && hr != RPC_E_CHANGED_MODE )
	{
		OutputDebugString( "GetWMIDeviceStats - Unable to initialize COM library.\n" );
		return 0;
	}

    // Set general COM security levels --------------------------
    // Note: If you are using Windows 2000, you need to specify
    // the default authentication credentials for a user by using
    // a SOLE_AUTHENTICATION_LIST structure in the pAuthList
    // parameter of CoInitializeSecurity ------------------------

    hr =  CoInitializeSecurity(
        NULL,
        -1,                          // COM authentication
        NULL,                        // Authentication services
        NULL,                        // Reserved
        RPC_C_AUTHN_LEVEL_DEFAULT,   // Default authentication
        RPC_C_IMP_LEVEL_IMPERSONATE, // Default Impersonation
        NULL,                        // Authentication info
        EOAC_NONE,                   // Additional capabilities
        NULL                         // Reserved
        );

    if ( FAILED( hr ) && hr != RPC_E_TOO_LATE )
    {
		OutputDebugString ( "GetWMIDeviceStats - Unable to initialize security.\n");
        if ( bUninitialize ) CoUninitialize();
        return 0;
    }

    // Obtain the initial locator to WMI
    IWbemLocator *pLoc = NULL;

    hr = CoCreateInstance(
        CLSID_WbemLocator,
        0,
        CLSCTX_INPROC_SERVER,
        IID_IWbemLocator, (LPVOID *) &pLoc);

    if ( FAILED( hr ) )
    {
		OutputDebugString ( "GetWMIDeviceStats - Failed to create IWbemLocator object.\n");
        if ( bUninitialize ) CoUninitialize();
        return 0;
    }

    // Connect to WMI through the IWbemLocator::ConnectServer method

    IWbemServices *pSvc = NULL;

    // Connect to the root\cimv2 namespace with
    // the current user and obtain pointer pSvc
    // to make IWbemServices calls.
    hr = pLoc->ConnectServer(
         _bstr_t(L"ROOT\\CIMV2"), // Object path of WMI namespace
         NULL,                    // User name. NULL = current user
         NULL,                    // User password. NULL = current
         0,                       // Locale. NULL indicates current
         NULL,                    // Security flags.
         0,                       // Authority (e.g. Kerberos)
         0,                       // Context object
         &pSvc                    // pointer to IWbemServices proxy
         );

    if ( FAILED( hr ) )
    {
		OutputDebugString ( "GetWMIDeviceStats - Could not connect.\n");
        pLoc->Release();
        if ( bUninitialize ) CoUninitialize();
        return 0;
    }

//	OutputDebugString ( L"GetWMIDeviceStats - Connected to ROOT\\CIMV2 WMI namespace\n");


    // Set security levels on the proxy

    hr = CoSetProxyBlanket(
       pSvc,                        // Indicates the proxy to set
       RPC_C_AUTHN_WINNT,           // RPC_C_AUTHN_xxx
       RPC_C_AUTHZ_NONE,            // RPC_C_AUTHZ_xxx
       NULL,                        // Server principal name
       RPC_C_AUTHN_LEVEL_CALL,      // RPC_C_AUTHN_LEVEL_xxx
       RPC_C_IMP_LEVEL_IMPERSONATE, // RPC_C_IMP_LEVEL_xxx
       NULL,                        // client identity
       EOAC_NONE                    // proxy capabilities
    );

    if ( FAILED( hr ) )
    {
		OutputDebugString ( "GetWMIDeviceStats - Could not set proxy blanket.\n");
        pSvc->Release();
        pLoc->Release();
        if ( bUninitialize ) CoUninitialize();
        return 0;
    }


    // Use the IWbemServices pointer to make requests of WMI

	//
	// --- Win32_VideoController --------------------------------------------------
	//

    IEnumWbemClassObject* pEnumerator = NULL;
    wchar_t query[160];
    swprintf_s( query, L"SELECT AdapterRAM FROM Win32_VideoController WHERE PNPDeviceID LIKE '%%VEN_%04X&DEV_%04X%%'", nVendorID, nDeviceID );
    hr = pSvc->ExecQuery( bstr_t("WQL"), bstr_t(query),
        WBEM_FLAG_FORWARD_ONLY | WBEM_FLAG_RETURN_IMMEDIATELY, NULL, &pEnumerator);

    if ( FAILED( hr ) )
    {
		OutputDebugString ( "GetWMIDeviceStats - Query for Win32_VideoController failed.\n");

		pSvc->Release();
        pLoc->Release();
        if ( bUninitialize ) CoUninitialize();
        return 0;
    }


    // Get the data from the above query
    IWbemClassObject *pclsObj = NULL;
    ULONG uReturn = 0;

    hr = pEnumerator->Next( WBEM_INFINITE, 1, &pclsObj, &uReturn );
    if ( SUCCEEDED( hr ) && uReturn )
    {
        VARIANT vtProp;
        VariantInit( &vtProp );
        hr = pclsObj->Get( L"AdapterRAM", 0, &vtProp, 0, 0 );
        if ( SUCCEEDED( hr ) && ( vtProp.vt == VT_I4 || vtProp.vt == VT_UI4 ) )
        {
            // AdapterRAM is uint32. The shader API returns a signed byte count.
            nBytes = vtProp.ulVal > INT_MAX ? INT_MAX : (int)vtProp.ulVal;
        }
        VariantClear( &vtProp );
        pclsObj->Release();
    }

    // Cleanup
    pSvc->Release();
    pLoc->Release();
    pEnumerator->Release();
    if ( bUninitialize ) CoUninitialize();

	return nBytes;
}

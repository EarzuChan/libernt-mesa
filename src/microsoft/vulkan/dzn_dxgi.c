/*
 * Copyright © Microsoft Corporation
 *
 * Permission is hereby granted, free of charge, to any person obtaining a
 * copy of this software and associated documentation files (the "Software"),
 * to deal in the Software without restriction, including without limitation
 * the rights to use, copy, modify, merge, publish, distribute, sublicense,
 * and/or sell copies of the Software, and to permit persons to whom the
 * Software is furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice (including the next
 * paragraph) shall be included in all copies or substantial portions of the
 * Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT.  IN NO EVENT SHALL
 * THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING
 * FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS
 * IN THE SOFTWARE.
 */

#define COBJMACROS
#include "dzn_physical_device_enum.h"
#include "dzn_dxgi.h"

#include "winddk_compat.h"
#include <d3dkmthk.h>

#include "util/log.h"

static bool
dzn_umd_is_bridge_or_software(const WCHAR *path)
{
   const WCHAR *base = path;
   const WCHAR *p;

   if (!path || !path[0])
      return true;

   for (p = path; *p; ++p) {
      if (*p == L'\\' || *p == L'/')
         base = p + 1;
   }

   return _wcsicmp(base, L"d3d12vk.dll") == 0 ||
          _wcsicmp(base, L"softgpud3d12.dll") == 0 ||
          _wcsicmp(base, L"d3d10warp.dll") == 0;
}

static bool
dzn_vk_manifest_is_bridge_or_software(const WCHAR *path)
{
   const WCHAR *base = path;
   const WCHAR *p;

   if (!path || !path[0])
      return true;

   for (p = path; *p; ++p) {
      if (*p == L'\\' || *p == L'/')
         base = p + 1;
   }

   return _wcsicmp(base, L"lvp_icd.json") == 0 ||
          _wcsicmp(base, L"dzn_icd.json") == 0;
}

static bool
dzn_adapter_has_native_vulkan_icd(D3DKMT_HANDLE hAdapter)
{
   const WCHAR *value_name = L"VulkanDriverName";
   BOOL wow64 = FALSE;
   static const UINT value_types[] = { REG_MULTI_SZ, REG_SZ };

   if (sizeof(void *) == sizeof(ULONG) &&
       IsWow64Process(GetCurrentProcess(), &wow64) && wow64)
      value_name = L"VulkanDriverNameWow";

   for (UINT ti = 0; ti < sizeof(value_types) / sizeof(value_types[0]); ++ti) {
      SIZE_T buf_size = sizeof(D3DDDI_QUERYREGISTRY_INFO) + 1024 * sizeof(WCHAR);
      D3DDDI_QUERYREGISTRY_INFO *info =
         (D3DDDI_QUERYREGISTRY_INFO *)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, buf_size);
      if (!info)
         return false;

      info->QueryType = D3DDDI_QUERYREGISTRY_ADAPTERKEY;
      info->ValueType = value_types[ti];
      wcsncpy(info->ValueName, value_name, (sizeof(info->ValueName) / sizeof(info->ValueName[0])) - 1);

      D3DKMT_QUERYADAPTERINFO query;
      memset(&query, 0, sizeof(query));
      query.hAdapter = hAdapter;
      query.Type = KMTQAITYPE_QUERYREGISTRY;
      query.pPrivateDriverData = info;
      query.PrivateDriverDataSize = (UINT)buf_size;

      bool found = false;
      if (D3DKMTQueryAdapterInfo(&query) >= 0 &&
          info->Status == D3DDDI_QUERYREGISTRY_STATUS_SUCCESS &&
          info->OutputValueSize >= sizeof(WCHAR)) {
         SIZE_T max_chars =
            (buf_size - FIELD_OFFSET(D3DDDI_QUERYREGISTRY_INFO, OutputString)) / sizeof(WCHAR);
         SIZE_T chars = info->OutputValueSize / sizeof(WCHAR);
         if (chars >= max_chars)
            chars = max_chars ? max_chars - 1 : 0;
         info->OutputString[chars] = 0;
         for (const WCHAR *p = info->OutputString; *p; p += wcslen(p) + 1) {
            if (!dzn_vk_manifest_is_bridge_or_software(p)) {
               found = true;
               break;
            }
            if (value_types[ti] == REG_SZ)
               break;
         }
      }
      HeapFree(GetProcessHeap(), 0, info);
      if (found)
         return true;
   }

   return false;
}

bool
dzn_adapter_is_allowed_on12(const struct dzn_physical_device_desc *desc)
{
   D3DKMT_OPENADAPTERFROMLUID open;
   D3DKMT_ADAPTERTYPE adapter_type;
   D3DKMT_UMDFILENAMEINFO umd_name;
   D3DKMT_QUERYADAPTERINFO query;
   D3DKMT_CLOSEADAPTER close_arg;
   bool allowed = false;

   if (!desc || desc->is_warp)
      return false;

   memset(&open, 0, sizeof(open));
   open.AdapterLuid = desc->adapter_luid;
   if (D3DKMTOpenAdapterFromLuid(&open) < 0)
      return false;

   memset(&adapter_type, 0, sizeof(adapter_type));
   memset(&query, 0, sizeof(query));
   query.hAdapter = open.hAdapter;
   query.Type = KMTQAITYPE_ADAPTERTYPE;
   query.pPrivateDriverData = &adapter_type;
   query.PrivateDriverDataSize = sizeof(adapter_type);
   if (D3DKMTQueryAdapterInfo(&query) >= 0 &&
       !adapter_type.SoftwareDevice && adapter_type.RenderSupported) {
      memset(&umd_name, 0, sizeof(umd_name));
      umd_name.Version = KMTUMDVERSION_DX12;
      query.Type = KMTQAITYPE_UMDRIVERNAME;
      query.pPrivateDriverData = &umd_name;
      query.PrivateDriverDataSize = sizeof(umd_name);
      if (D3DKMTQueryAdapterInfo(&query) >= 0) {
         umd_name.UmdFileName[MAX_PATH - 1] = 0;
         if (!dzn_umd_is_bridge_or_software(umd_name.UmdFileName) &&
             !dzn_adapter_has_native_vulkan_icd(open.hAdapter))
            allowed = true;
      }
   }

   close_arg.hAdapter = open.hAdapter;
   (void)D3DKMTCloseAdapter(&close_arg);
   return allowed;
}

VkResult
dzn_enumerate_physical_devices_dxgi(struct vk_instance *instance)
{
   IDXGIFactory4 *factory = dxgi_get_factory(false);
   if (!factory)
      return VK_ERROR_INITIALIZATION_FAILED;
   IDXGIAdapter1 *adapter = NULL;
   VkResult result = VK_SUCCESS;
   for (UINT i = 0; SUCCEEDED(IDXGIFactory4_EnumAdapters1(factory, i, &adapter)); ++i) {
      DXGI_ADAPTER_DESC1 dxgi_desc;
      IDXGIAdapter1_GetDesc1(adapter, &dxgi_desc);

      struct dzn_physical_device_desc desc = {
         .adapter_luid = dxgi_desc.AdapterLuid,
         .vendor_id = dxgi_desc.VendorId,
         .device_id = dxgi_desc.DeviceId,
         .subsys_id = dxgi_desc.SubSysId,
         .revision = dxgi_desc.Revision,
         .shared_system_memory = dxgi_desc.SharedSystemMemory,
         .dedicated_system_memory = dxgi_desc.DedicatedSystemMemory,
         .dedicated_video_memory = dxgi_desc.DedicatedVideoMemory,
         .is_warp = (dxgi_desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) != 0,
      };
      WideCharToMultiByte(CP_ACP, 0, dxgi_desc.Description,
                          (int)(sizeof(dxgi_desc.Description) / sizeof(dxgi_desc.Description[0])),
                          desc.description,
                          (int)(sizeof(desc.description) / sizeof(desc.description[0])),
                          NULL, NULL);
      result =
         dzn_instance_add_physical_device(instance, (IUnknown *)adapter, &desc);

      IDXGIAdapter1_Release(adapter);

      if (result != VK_SUCCESS)
         break;
    }

   IDXGIFactory4_Release(factory);

   return result;
}

IDXGIFactory4 *
dxgi_get_factory(bool debug)
{
   static const GUID IID_IDXGIFactory4 = {
      0x1bc6ea02, 0xef36, 0x464f,
      { 0xbf, 0x0c, 0x21, 0xca, 0x39, 0xe5, 0x16, 0x8a }
   };

   HMODULE dxgi_mod = LoadLibraryA("DXGI.DLL");
   if (!dxgi_mod) {
      mesa_loge("failed to load DXGI.DLL\n");
      return NULL;
   }

   typedef HRESULT(WINAPI *PFN_CREATE_DXGI_FACTORY2)(UINT flags, REFIID riid, void **ppFactory);
   PFN_CREATE_DXGI_FACTORY2 CreateDXGIFactory2;

   CreateDXGIFactory2 = (PFN_CREATE_DXGI_FACTORY2)GetProcAddress(dxgi_mod, "CreateDXGIFactory2");
   if (!CreateDXGIFactory2) {
      mesa_loge("failed to load CreateDXGIFactory2 from DXGI.DLL\n");
      return NULL;
   }

   UINT flags = 0;
   if (debug)
      flags |= DXGI_CREATE_FACTORY_DEBUG;

   IDXGIFactory4 *factory;
   HRESULT hr = CreateDXGIFactory2(flags, &IID_IDXGIFactory4, (void **)&factory);
   if (FAILED(hr)) {
      mesa_loge("CreateDXGIFactory2 failed: %08x\n", (int32_t)hr);
      return NULL;
   }

   return factory;
}

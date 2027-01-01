/* SPDX-License-Identifier: GPL-3.0-only
 * D3DX9_43.dll of GunRun's own, beside librashader.dll. The library doesn't load without a file of this name, which
 * comes with Microsoft's old DirectX runtime (June 2010) and not with Windows. It wants one function of it, for
 * Direct3D 9. GunRun draws its shaders with OpenGL, Vulkan and Direct3D 11, so that function is never called; if it
 * is, it says that it isn't there. */
__declspec(dllexport) long __stdcall D3DXGetShaderConstantTable(const void *function, void **table) {
    (void)function;
    if (table) *table = 0;
    return (long)0x80004001; /* E_NOTIMPL */
}

int __stdcall DllMainCRTStartup(void *module, unsigned long reason, void *reserved) {
    (void)module, (void)reason, (void)reserved;
    return 1;
}

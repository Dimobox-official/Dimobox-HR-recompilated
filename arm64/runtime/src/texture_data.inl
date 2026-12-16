// D3D11_SUBRESOURCE_DATA has a 32-bit pointer in the original binary.
// Compute the exact last byte read by the upload, including BC block formats.
static HRESULT texture_span(const D3D11_TEXTURE2D_DESC &d, uint32_t width,
                            uint32_t height, uint32_t ptr, uint32_t pitch) {
    uint32_t f = d.Format, bytes = 0, block = 1;
    if (f >= 1 && f <= 4) bytes = 16;
    else if (f >= 5 && f <= 8) bytes = 12;
    else if (f >= 9 && f <= 22) bytes = 8;
    else if ((f >= 23 && f <= 47) || (f >= 87 && f <= 93) || f == 67) bytes = 4;
    else if ((f >= 48 && f <= 59) || f == 85 || f == 86 || f == 115) bytes = 2;
    else if (f >= 60 && f <= 65) bytes = 1;
    else if ((f >= 70 && f <= 84) || (f >= 94 && f <= 99)) {
        block = 4;
        bytes = (f <= 72 || (f >= 79 && f <= 81)) ? 8 : 16;
    } else return E_NOTIMPL;

    uint32_t row = (((width ? width : 1) + block - 1) / block) * bytes;
    uint32_t rows = ((height ? height : 1) + block - 1) / block;
    uint64_t span = uint64_t(rows-1) * pitch + row;
    if (pitch < row || span > UINT32_MAX || !ptr || !void_vm_readable(ptr, uint32_t(span)))
        return E_INVALIDARG;
    return S_OK;
}
static HRESULT texture_data(const D3D11_TEXTURE2D_DESC &d, uint32_t src,
                            std::vector<D3D11_SUBRESOURCE_DATA> &data) {
    if (!src) return S_OK;
    if (!d.Width || !d.Height || d.Width > 16384 || d.Height > 16384 ||
        !d.ArraySize || d.ArraySize > 2048 || d.SampleDesc.Count != 1) return E_INVALIDARG;
    uint32_t max_levels = 32 - __builtin_clz(d.Width | d.Height);
    uint32_t levels = d.MipLevels ? d.MipLevels : max_levels;
    if (levels > max_levels) return E_INVALIDARG;
    uint32_t count = d.ArraySize * levels;
    if (!void_vm_readable(src, 12 * count)) return E_POINTER;
    data.resize(count);
    for (uint32_t i=0; i<count; ++i, src += 12) {
        uint32_t mip = i % levels;
        uint32_t width = d.Width >> mip, height = d.Height >> mip;
        uint32_t ptr = MEM32(src), pitch = MEM32(src+4);
        HRESULT hr = texture_span(d,width,height,ptr,pitch);
        if (FAILED(hr)) return hr;
        data[i] = {GPTR(ptr), pitch, MEM32(src+8)};
    }
    return S_OK;
}

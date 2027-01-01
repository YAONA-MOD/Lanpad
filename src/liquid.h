#pragma once
#include "../build/lens_vs.h"
#include "../build/lens_ps.h"
#include "../build/cpu_ps.h"
#include "../build/island_ps.h"
// D3D11 与 D2D 共用 GPU 纹理。各个材质的着色在 BeginDraw 前完成，避免来回读屏。
struct LensPass {
    struct Surface {
        Bitmap art;
        ComPtr<ID3D11RenderTargetView> rtv;
        float w = 0, h = 0;
        array<float, 24> last{};
        bool valid = false;
    };
    float tint=0, gloss=1, grain=.3f, depth=1.1f;
    float material = 2, accent = 0, swell = 0, side = 0;
    float pass = .55f, bend = 1;
    Surface attached;
    ComPtr<ID3D11PixelShader> attachedPS;
    Surface dock, editor, search, settings, modal, sheen, popover, flyout, sheet, prompt, spot, fileLens;
    map<wstring, Surface> mini;
    ComPtr<ID3D11Device> dev;
    ComPtr<ID3D11DeviceContext> ctx;
    ComPtr<ID3D11VertexShader> vs;
    ComPtr<ID3D11PixelShader> ps;
    ComPtr<ID3D11SamplerState> sampler;
    ComPtr<ID3D11Buffer> params;
    ComPtr<ID3D11ShaderResourceView> wall, blur, uiBlur, fineGrid, fineUI;
    float W, H, dpi;
    // Shader objects stay valid only on the parked device. Never retain the context or UI surfaces.
    struct Programs {
        ComPtr<ID3D11VertexShader> vertex;
        ComPtr<ID3D11PixelShader> pixel;
        bool software = false;
    };
    bool software = false;
    bool started = false;
    void init(ID3D11Device *d, float w, float h, float unit, bool cpu, const Programs *saved, bool island = false) {
        software = cpu;
        W = w;
        H = h;
        dpi = unit;
        dev = d;
        dev->GetImmediateContext(&ctx);
        if (saved && saved->vertex && saved->pixel) {
            vs = saved->vertex;
            ps = saved->pixel;
        } else {
            check(dev->CreateVertexShader(lensVS, sizeof(lensVS), nullptr, &vs));
            if(island) check(dev->CreatePixelShader(islandPS92,sizeof(islandPS92),nullptr,&ps));
            else check(dev->CreatePixelShader(cpu ? cpuPS : lensPS, cpu ? sizeof(cpuPS) : sizeof(lensPS), nullptr, &ps));
        }
        D3D11_SAMPLER_DESC sd = {};
        sd.AddressU = sd.AddressV = sd.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
        sd.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
        sd.MaxLOD = D3D11_FLOAT32_MAX;
        sd.ComparisonFunc = D3D11_COMPARISON_NEVER;
        check(dev->CreateSamplerState(&sd, &sampler));
        D3D11_BUFFER_DESC bd = {};
        bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        bd.ByteWidth = 96;
        bd.Usage = D3D11_USAGE_DEFAULT;
        check(dev->CreateBuffer(&bd, nullptr, &params));
    }
    void source(Bitmap b, bool grid, bool chrome = false, bool fine = false) {
        ComPtr<IDXGISurface> dx;
        check(b->GetSurface(&dx));
        ComPtr<ID3D11Texture2D> tex;
        check(dx.As(&tex));
        auto &srv = fine ? (chrome ? fineUI : fineGrid) : chrome ? uiBlur : grid ? blur : wall;
        srv.Reset();
        check(dev->CreateShaderResourceView(tex.Get(), nullptr, &srv));
        if (chrome) {
            editor.valid = popover.valid = flyout.valid = sheet.valid = prompt.valid = false;
            return;
        }
        if (!grid) {
            dock.valid = search.valid = settings.valid = spot.valid = fileLens.valid = false;
            mini.clear();
        }
        modal.valid = false;
    }
    void allocate(ID2D1DeviceContext *dc, Surface &s, int w, int h) {
        s.w = float(w);
        s.h = float(h);
        D3D11_TEXTURE2D_DESC td = {};
        td.Width = w;
        td.Height = h;
        td.MipLevels = td.ArraySize = td.SampleDesc.Count = 1;
        td.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        td.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
        ComPtr<ID3D11Texture2D> tex;
        check(dev->CreateTexture2D(&td, nullptr, &tex));
        check(dev->CreateRenderTargetView(tex.Get(), nullptr, &s.rtv));
        ComPtr<IDXGISurface> surface;
        check(tex.As(&surface));
        auto prop = BitmapProperties1(D2D1_BITMAP_OPTIONS_NONE,
                                      PixelFormat(td.Format, D2D1_ALPHA_MODE_PREMULTIPLIED));
        check(dc->CreateBitmapFromDxgiSurface(surface.Get(), &prop, &s.art));
    }
    void draw(ID2D1DeviceContext *dc, Surface &s, Box b, float radius, P mouse, float active, int type,
              float mix = 0) {
        if (type == 10 && s.art && ((side != 0) != (s.w < s.h)))
            s = {};
        if (!s.art) {
            int w = type == 2 ? int(ceil(946 * min(dpi, 2.f))) : type == 0 ? 1120 : 200;
            int h = type == 2 ? int(ceil(680 * min(dpi, 2.f))) : type == 0 ? 92 : 200;
            if (type >= 4) {
                w = type == 4 ? 892 : type == 5 ? 562 : type == 6 ? 486 : 736;
                h = type == 4 ? 1370 : type == 5 ? 680 : type == 6 ? 820 : 426;
            }
            if (type == 8) {
                w = 1360;
                h = 1260;
            }
            if (type == 9) {
                w = 864;
                h = 1136;
            }
            if (type == 4) {
                w = 1600;
                h = 1364;
            }
            if (type == 10) {
                w = 2070;
                h = 232;
                if (side)
                    swap(w, h);
            }
            if (type == 5)
                h = 1210;
            if (type >= 4 && dpi < 1.86f) {
                float ratio = clamp(dpi * .57f, .51f, 1.f);
                w = int(w * ratio);
                h = int(h * ratio);
            }
            // Keep text, icons and all hit testing at native resolution on WARP.
            if (software && type == 0 && &s == &settings)
                w = h = 96;
            if (software && (type == 1 || type == 3))
                w = h = clamp(int(96 * dpi), 112, 192);
            if (software && (type == 2 || type >= 4)) {
                float scale = min(1.f, sqrtf(410000.f / (w * h)));
                w = int(w * scale);
                h = int(h * scale);
            }
            allocate(dc, s, w, h);
        }
        array<float, 24> uniforms = {(b.left + b.right) / 2,
                                     (b.top + b.bottom) / 2,
                                     b.right - b.left,
                                     b.bottom - b.top,
                                     W,
                                     H,
                                     radius,
                                     bend,
                                     mouse.x,
                                     mouse.y,
                                     clamp1(active),
                                     float(type),
                                     s.w,
                                     s.h,
                                     mix,
                                     pass,
                                     material,
                                     accent,
                                     type == 10 ? swell : 0,
                                     type == 10 ? side : 0,tint,gloss,grain,depth};
        render(s, uniforms, type);
    }
    void render(Surface &s,const array<float,24> &uniforms,int type) {
        if (s.valid && s.last == uniforms)
            return;
        s.valid = true;
        s.last = uniforms;
        if (!started) {
            // 清除 D2D 可能留下的裁剪状态，再绑定全屏三角形。
            ctx->ClearState();
            ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
            ctx->VSSetShader(vs.Get(), nullptr, 0);
            if (type == -2 && !attachedPS)
                check(dev->CreatePixelShader(islandPS92, sizeof(islandPS92), nullptr, &attachedPS));
            ctx->PSSetShader(type == -2 ? attachedPS.Get() : ps.Get(), nullptr, 0);
            ctx->PSSetSamplers(0, 1, sampler.GetAddressOf());
            ctx->PSSetConstantBuffers(0, 1, params.GetAddressOf());
            started = true;
        }
        auto &sample = type >= 4 && type != 8 && type != 10 && uiBlur ? uiBlur
                       : type == 2 && blur                            ? blur
                                                                      : wall;
        ID3D11ShaderResourceView *views[] = {sample.Get(), &sample == &uiBlur && fineUI   ? fineUI.Get()
                                                           : &sample == &blur && fineGrid ? fineGrid.Get()
                                                                                          : wall.Get()};
        ctx->PSSetShaderResources(0, 2, views);
        ctx->UpdateSubresource(params.Get(), 0, nullptr, uniforms.data(), 0, 0);
        D3D11_VIEWPORT vp = {0, 0, s.w, s.h, 0, 1};
        ctx->RSSetViewports(1, &vp);
        ctx->OMSetRenderTargets(1, s.rtv.GetAddressOf(), nullptr);
        ctx->Draw(3, 0);
    }
    void finish() {
        if (!started)
            return;
        ID3D11ShaderResourceView *off[2] = {};
        ctx->PSSetShaderResources(0, 2, off);
        ctx->OMSetRenderTargets(0, nullptr, nullptr);
        started = false;
    }
};

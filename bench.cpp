// How long Direct2D takes to paint the menu's frames in software, the way ViceHook's overlay does (a DC render target).
#include <windows.h>
#include <d2d1.h>
#include <dwrite.h>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
#include <algorithm>
#pragma comment(lib, "d2d1")
#pragma comment(lib, "dwrite")
#pragma comment(lib, "gdi32")
struct It { char k; std::vector<float> v; unsigned c = 0, c2 = 0; int a = 0, f = 0; std::wstring t; };
static D2D1_COLOR_F col(unsigned c) { return D2D1::ColorF(((c >> 24) & 255) / 255.f, ((c >> 16) & 255) / 255.f, ((c >> 8) & 255) / 255.f, (c & 255) / 255.f); }
static std::vector<It> load(const char* p) {
    std::ifstream in(p); std::string line; std::vector<It> out;
    while (std::getline(in, line)) {
        std::istringstream s(line); It i; s >> i.k; auto rd = [&](int n) { for (int k = 0; k < n; ++k) { float x; s >> x; i.v.push_back(x); } };
        if (i.k == 'R') rd(4), s >> i.c; else if (i.k == 'G') rd(6), s >> i.c >> i.c2 >> i.a; else if (i.k == 'P') { int n; s >> n; rd(n * 2), s >> i.c; }
        else if (i.k == 'L') rd(5), s >> i.c; else if (i.k == 'I') rd(9); else if (i.k == 'T') { rd(3), s >> i.c >> i.a >> i.f; std::string t; std::getline(s, t); i.t.assign(t.begin(), t.end()); }
        out.push_back(i);
    }
    return out;
}
int main(int argc, char** argv) {
    ID2D1Factory* f; D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, &f);
    IDWriteFactory* dw; DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory), (IUnknown**)&dw);
    for (int H : {1080, 2160}) {
        const int W = H * 16 / 9;
        HDC mem = CreateCompatibleDC(nullptr); BITMAPINFO bi{}; bi.bmiHeader = {sizeof bi.bmiHeader, W, -H, 1, 32, BI_RGB}; void* bits;
        SelectObject(mem, CreateDIBSection(mem, &bi, DIB_RGB_COLORS, &bits, nullptr, 0));
        ID2D1DCRenderTarget* rt; auto pr = D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_SOFTWARE, D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED), 96, 96);
        f->CreateDCRenderTarget(&pr, &rt);
        const int uw = W * 36 / 100; RECT r{0, 0, uw, H}; rt->BindDC(mem, &r);
        std::vector<unsigned> px(1120 * 630); for (size_t i = 0; i < px.size(); ++i) px[i] = 0xFF000000 | unsigned(i * 2654435761u >> 8);
        ID2D1Bitmap* bmp; rt->CreateBitmap(D2D1::SizeU(1120, 630), px.data(), 1120 * 4, D2D1::BitmapProperties(D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED)), &bmp);
        ID2D1SolidColorBrush* b; rt->CreateSolidColorBrush(col(255), &b);
        for (int a = 1; a < argc; ++a) {
            const auto items = load(argv[a]); std::vector<double> ms; std::vector<IDWriteTextLayout*> lay(items.size());
            for (int n = 0; n < 40; ++n) {
                const auto t0 = std::chrono::steady_clock::now();
                rt->BindDC(mem, &r); rt->BeginDraw(); rt->Clear(D2D1::ColorF(0, 0, 0, 0));
                for (size_t q = 0; q < items.size(); ++q) {
                    const It& i = items[q]; const float* v = i.v.data();
                    if (i.k == 'R') b->SetColor(col(i.c)), rt->FillRectangle(D2D1::RectF(v[0] * W, v[1] * H, (v[0] + v[2]) * W, (v[1] + v[3]) * H), b);
                    else if (i.k == 'L') b->SetColor(col(i.c)), rt->DrawLine({v[0] * W, v[1] * H}, {v[2] * W, v[3] * H}, b, (std::max)(.5f, v[4] * H));
                    else if (i.k == 'I') { auto s = D2D1::RectF(v[0], v[1], v[0] + v[2], v[1] + v[3]); rt->DrawBitmap(bmp, D2D1::RectF(v[4] * W, v[5] * H, (v[4] + v[6]) * W, (v[5] + v[7]) * H), v[8], D2D1_BITMAP_INTERPOLATION_MODE_LINEAR, &s); }
                    else if (i.k == 'P') { ID2D1PathGeometry* p; ID2D1GeometrySink* s; f->CreatePathGeometry(&p); p->Open(&s); s->BeginFigure({v[0] * W, v[1] * H}, D2D1_FIGURE_BEGIN_FILLED); for (size_t k = 2; k + 1 < i.v.size(); k += 2) s->AddLine({v[k] * W, v[k + 1] * H}); s->EndFigure(D2D1_FIGURE_END_CLOSED); s->Close(); b->SetColor(col(i.c)); rt->FillGeometry(p, b); s->Release(); p->Release(); }
                    else if (i.k == 'G') {
                        const float x0 = v[0] * W, y0 = v[1] * H, x1 = x0 + v[2] * W, y1 = y0 + v[3] * H, rr = (std::min)(v[4] * H, (std::min)(x1 - x0, y1 - y0) / 2), lw = v[5] * H;
                        D2D1_GRADIENT_STOP st[2] = {{0, col(i.c)}, {1, col(i.c2)}}; ID2D1GradientStopCollection* c; ID2D1LinearGradientBrush* g; rt->CreateGradientStopCollection(st, 2, &c);
                        rt->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties({x0, y0}, i.a ? D2D1::Point2F(x1, y0) : D2D1::Point2F(x0, y1)), c, &g);
                        if (lw > 0) { const float in = lw / 2; rt->DrawRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(x0 + in, y0 + in, x1 - in, y1 - in), (std::max)(0.f, rr - in), (std::max)(0.f, rr - in)), g, lw); }
                        else rt->FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(x0, y0, x1, y1), rr, rr), g);
                        g->Release(); c->Release();
                    } else if (i.k == 'T') {
                        if (!lay[q]) { IDWriteTextFormat* tf; dw->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, v[2] * H, L"en-us", &tf); dw->CreateTextLayout(i.t.c_str(), UINT32(i.t.size()), tf, 4000, 400, &lay[q]); tf->Release(); }
                        b->SetColor(col(i.c)); rt->DrawTextLayout({v[0] * W, v[1] * H}, lay[q], b);
                    }
                }
                rt->EndDraw(); ms.push_back(std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
            }
            std::sort(ms.begin(), ms.end()); printf("%4d  %-34s %4zu calls  %6.2f ms (median of 40)\n", H, argv[a], items.size(), ms[20]);
        }
    }
}

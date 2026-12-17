#include "wordmark.h"
#include "wordmark_data.inc"

namespace {
struct Part { const float* d; size_t n; };
struct Mark { float w, h; Part parts[3]; };
const Mark MARKS[2] = {
    {WM_MON_W, WM_MON_H, {{WM_MON_NIMBUS, _countof(WM_MON_NIMBUS)}, {WM_MON_SUFFIX, _countof(WM_MON_SUFFIX)}, {WM_MON_SWOOSH, _countof(WM_MON_SWOOSH)}}},
    {WM_CHK_W, WM_CHK_H, {{WM_CHK_NIMBUS, _countof(WM_CHK_NIMBUS)}, {WM_CHK_SUFFIX, _countof(WM_CHK_SUFFIX)}, {WM_CHK_SWOOSH, _countof(WM_CHK_SWOOSH)}}},
};
ID2D1Factory* g_fac = nullptr;
ID2D1PathGeometry* g_geo[2][3] = {};

ID2D1PathGeometry* build(ID2D1Factory* f, const Part& p) {
    ID2D1PathGeometry* g = nullptr;
    ID2D1GeometrySink* s = nullptr;
    if (FAILED(f->CreatePathGeometry(&g)) || FAILED(g->Open(&s))) { if (g) g->Release(); return nullptr; }
    s->SetFillMode(D2D1_FILL_MODE_ALTERNATE);  // gaurile literelor (b, O) prin regula par-impar
    bool open = false;
    for (size_t i = 0; i < p.n;) {
        int op = (int)p.d[i++];
        if (op == 0) {
            if (open) s->EndFigure(D2D1_FIGURE_END_CLOSED);
            s->BeginFigure(D2D1::Point2F(p.d[i], p.d[i + 1]), D2D1_FIGURE_BEGIN_FILLED); i += 2; open = true;
        } else if (op == 1) {
            s->AddLine(D2D1::Point2F(p.d[i], p.d[i + 1])); i += 2;
        } else if (op == 2) {
            s->AddBezier(D2D1::BezierSegment(D2D1::Point2F(p.d[i], p.d[i + 1]), D2D1::Point2F(p.d[i + 2], p.d[i + 3]), D2D1::Point2F(p.d[i + 4], p.d[i + 5]))); i += 6;
        } else {
            if (open) s->EndFigure(D2D1_FIGURE_END_CLOSED);
            open = false;
        }
    }
    if (open) s->EndFigure(D2D1_FIGURE_END_CLOSED);
    s->Close(); s->Release();
    return g;
}
}  // namespace

void wordmarkRelease() {
    for (auto& m : g_geo) for (auto& g : m) if (g) { g->Release(); g = nullptr; }
    if (g_fac) { g_fac->Release(); g_fac = nullptr; }
}

float wordmarkWidth(WordmarkId id, float h) { return h * MARKS[id].w / MARKS[id].h; }

float wordmarkDraw(ID2D1RenderTarget* rt, WordmarkId id, float x, float y, float h,
                   D2D1_COLOR_F nimbus, D2D1_COLOR_F accent, bool swoosh) {
    ID2D1Factory* f = nullptr;
    rt->GetFactory(&f);
    if (f != g_fac) { wordmarkRelease(); g_fac = f; } else f->Release();
    const Mark& m = MARKS[id];
    float sc = h / m.h;
    D2D1_MATRIX_3X2_F old;
    rt->GetTransform(&old);
    rt->SetTransform(D2D1::Matrix3x2F::Scale(sc, sc) * D2D1::Matrix3x2F::Translation(x, y) * old);
    for (int i = 0; i < 3; i++) {
        if (i == 2 && !swoosh) continue;
        if (!g_geo[id][i]) g_geo[id][i] = build(g_fac, m.parts[i]);
        if (!g_geo[id][i]) continue;
        ID2D1SolidColorBrush* b = nullptr;
        if (SUCCEEDED(rt->CreateSolidColorBrush(i == 0 ? nimbus : accent, &b))) { rt->FillGeometry(g_geo[id][i], b); b->Release(); }
    }
    rt->SetTransform(old);
    return m.w * sc;
}

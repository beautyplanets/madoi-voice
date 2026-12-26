// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#include "d2dview.h"

#include <windowsx.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <cwchar>

using namespace Steinberg;

namespace Madoi {

namespace {

constexpr UINT_PTR kTimerId = 1;
constexpr UINT kTimerMs = 15;

// ウィンドウクラス(DLL ごとに別名にする。同じプロセスに別のプラグインが読まれても衝突しない)
int gClassRefs = 0;
wchar_t gClassName[64] = {};
wchar_t gPopupClassName[64] = {};

} // namespace

const wchar_t* D2DView::popupClassName ()
{
	return gPopupClassName;
}

D2DView::D2DView (int defaultWidth, int defaultHeight, int minWidth, int minHeight)
: defaultWidth_ (defaultWidth), defaultHeight_ (defaultHeight), minWidth_ (minWidth), minHeight_ (minHeight)
{
	// ホストが setContentScaleFactor を呼ばない場合に備えて、システムの DPI で初期サイズを決める
	// (DPI 非対応のホストでは 96 が返るので等倍になる)
	contentScale_ = static_cast<float> (GetDpiForSystem ()) / 96.0f;
	if (contentScale_ < 1.0f)
		contentScale_ = 1.0f;
	ViewRect r (0, 0, static_cast<int32> (defaultWidth_ * contentScale_),
	            static_cast<int32> (defaultHeight_ * contentScale_));
	setRect (r);

	QueryPerformanceFrequency (&qpcFreq_);
	QueryPerformanceCounter (&lastTick_);

	D2D1CreateFactory (D2D1_FACTORY_TYPE_SINGLE_THREADED, d2dFactory_.GetAddressOf ());
	DWriteCreateFactory (DWRITE_FACTORY_TYPE_SHARED, __uuidof (IDWriteFactory),
	                     reinterpret_cast<IUnknown**> (dwFactory_.GetAddressOf ()));
	createTextFormats ();
}

D2DView::~D2DView ()
{
	destroyWindow ();
}

//------------------------------------------------------------------------------
// IPlugView
//------------------------------------------------------------------------------
tresult PLUGIN_API D2DView::isPlatformTypeSupported (FIDString type)
{
	if (type && std::strcmp (type, kPlatformTypeHWND) == 0)
		return kResultTrue;
	return kResultFalse;
}

tresult PLUGIN_API D2DView::attached (void* parent, FIDString type)
{
	if (!parent || isPlatformTypeSupported (type) != kResultTrue)
		return kResultFalse;
	if (!createWindow (static_cast<HWND> (parent)))
		return kResultFalse;
	return CPluginView::attached (parent, type);
}

tresult PLUGIN_API D2DView::removed ()
{
	destroyWindow ();
	return CPluginView::removed ();
}

tresult PLUGIN_API D2DView::onSize (ViewRect* newSize)
{
	CPluginView::onSize (newSize);
	if (hwnd_ && newSize)
	{
		SetWindowPos (hwnd_, nullptr, 0, 0, newSize->getWidth (), newSize->getHeight (),
		              SWP_NOZORDER | SWP_NOMOVE | SWP_NOACTIVATE);
	}
	return kResultTrue;
}

tresult PLUGIN_API D2DView::checkSizeConstraint (ViewRect* r)
{
	if (!r)
		return kInvalidArgument;
	const int32 minW = static_cast<int32> (minWidth_ * contentScale_);
	const int32 minH = static_cast<int32> (minHeight_ * contentScale_);
	if (r->getWidth () < minW)
		r->right = r->left + minW;
	if (r->getHeight () < minH)
		r->bottom = r->top + minH;
	return kResultTrue;
}

// ホストがホイールをプラグインに渡してくる場合(子ウィンドウにフォーカスが無いとき)
tresult PLUGIN_API D2DView::onWheel (float distance)
{
	if (!hover_)
		return kResultFalse;
	return onWheelNotches (distance, GetKeyState (VK_CONTROL) < 0, GetKeyState (VK_SHIFT) < 0)
	           ? kResultTrue
	           : kResultFalse;
}

tresult PLUGIN_API D2DView::onKeyDown (char16 key, int16 /*keyCode*/, int16 modifiers)
{
	constexpr int16 kShift = 1 << 0;   // KeyModifier::kShiftKey
	constexpr int16 kCommand = 1 << 2; // KeyModifier::kCommandKey(Windows では Ctrl)
	const bool ctrl = (modifiers & kCommand) != 0 || GetKeyState (VK_CONTROL) < 0;
	const bool shift = (modifiers & kShift) != 0 || GetKeyState (VK_SHIFT) < 0;
	return onKey (static_cast<wchar_t> (towupper (key)), ctrl, shift) ? kResultTrue : kResultFalse;
}

tresult PLUGIN_API D2DView::setContentScaleFactor (ScaleFactor factor)
{
	if (factor <= 0.0f || std::fabs (factor - contentScale_) < 0.01f)
		return kResultTrue;

	const float ratio = factor / contentScale_;
	contentScale_ = factor;
	ViewRect r = getRect ();
	ViewRect nr (0, 0, static_cast<int32> (r.getWidth () * ratio), static_cast<int32> (r.getHeight () * ratio));
	if (plugFrame && hwnd_)
		plugFrame->resizeView (this, &nr); // ホストが onSize を呼び返す
	else
		setRect (nr);
	return kResultTrue;
}

//------------------------------------------------------------------------------
// ウィンドウ
//------------------------------------------------------------------------------
bool D2DView::createWindow (HWND parent)
{
	if (hwnd_)
		return true;

	HINSTANCE hinst = moduleInstance ();
	if (gClassRefs == 0)
	{
		swprintf (gClassName, 64, L"MadoiView_%p", static_cast<void*> (hinst));
		WNDCLASSEXW wc = {};
		wc.cbSize = sizeof (wc);
		wc.style = CS_DBLCLKS;
		wc.lpfnWndProc = &D2DView::wndProc;
		wc.hInstance = hinst;
		wc.hCursor = LoadCursorW (nullptr, IDC_ARROW);
		wc.lpszClassName = gClassName;
		if (!RegisterClassExW (&wc) && GetLastError () != ERROR_CLASS_ALREADY_EXISTS)
			return false;

		swprintf (gPopupClassName, 64, L"MadoiPopup_%p", static_cast<void*> (hinst));
		WNDCLASSEXW pc = {};
		pc.cbSize = sizeof (pc);
		pc.lpfnWndProc = &D2DView::popupProc;
		pc.hInstance = hinst;
		pc.hCursor = LoadCursorW (nullptr, IDC_ARROW);
		pc.hbrBackground = reinterpret_cast<HBRUSH> (COLOR_BTNFACE + 1);
		pc.lpszClassName = gPopupClassName;
		RegisterClassExW (&pc);
	}
	++gClassRefs;

	const ViewRect& r = getRect ();
	HWND hwnd = CreateWindowExW (0, gClassName, L"", WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS | WS_CLIPCHILDREN,
	                             0, 0, r.getWidth (), r.getHeight (), parent, nullptr, hinst, this);
	if (!hwnd)
	{
		hwnd_ = nullptr;
		if (--gClassRefs == 0)
		{
			UnregisterClassW (gClassName, hinst);
			UnregisterClassW (gPopupClassName, hinst);
		}
		return false;
	}

	QueryPerformanceCounter (&lastTick_);
	SetTimer (hwnd_, kTimerId, kTimerMs, nullptr);
	return true;
}

void D2DView::destroyWindow ()
{
	if (!hwnd_)
		return;
	onWindowDestroying ();
	HWND hwnd = hwnd_;
	KillTimer (hwnd, kTimerId);
	discardDeviceResources ();
	SetWindowLongPtrW (hwnd, GWLP_USERDATA, 0);
	hwnd_ = nullptr;
	DestroyWindow (hwnd);
	if (--gClassRefs == 0)
	{
		UnregisterClassW (gClassName, moduleInstance ());
		UnregisterClassW (gPopupClassName, moduleInstance ());
	}
	hover_ = false;
	trackingLeave_ = false;
}

LRESULT CALLBACK D2DView::wndProc (HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
	if (msg == WM_NCCREATE)
	{
		auto* cs = reinterpret_cast<CREATESTRUCTW*> (lp);
		auto* self = static_cast<D2DView*> (cs->lpCreateParams);
		SetWindowLongPtrW (hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR> (self));
		if (self)
			self->hwnd_ = hwnd;
	}
	auto* self = reinterpret_cast<D2DView*> (GetWindowLongPtrW (hwnd, GWLP_USERDATA));
	if (self && self->hwnd_ == hwnd)
		return self->handleMessage (msg, wp, lp);
	return DefWindowProcW (hwnd, msg, wp, lp);
}

LRESULT CALLBACK D2DView::popupProc (HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
	if (msg == WM_NCCREATE)
	{
		auto* cs = reinterpret_cast<CREATESTRUCTW*> (lp);
		SetWindowLongPtrW (hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR> (cs->lpCreateParams));
	}
	auto* self = reinterpret_cast<D2DView*> (GetWindowLongPtrW (hwnd, GWLP_USERDATA));
	if (self)
		return self->handlePopupMessage (hwnd, msg, wp, lp);
	return DefWindowProcW (hwnd, msg, wp, lp);
}

LRESULT D2DView::handlePopupMessage (HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
	return DefWindowProcW (hwnd, msg, wp, lp);
}

void D2DView::trackMouse (LPARAM lp)
{
	const float s = dpiScale ();
	mouseX_ = GET_X_LPARAM (lp) / s;
	mouseY_ = GET_Y_LPARAM (lp) / s;
	hover_ = true;
	if (!trackingLeave_)
	{
		TRACKMOUSEEVENT tme = {sizeof (tme), TME_LEAVE, hwnd_, 0};
		trackingLeave_ = TrackMouseEvent (&tme) != FALSE;
	}
}

LRESULT D2DView::handleMessage (UINT msg, WPARAM wp, LPARAM lp)
{
	switch (msg)
	{
		case WM_ERASEBKGND: return 1;

		case WM_PAINT:
		{
			PAINTSTRUCT ps;
			BeginPaint (hwnd_, &ps);
			render ();
			EndPaint (hwnd_, &ps);
			return 0;
		}

		case WM_SIZE:
			if (rt_)
				rt_->Resize (D2D1::SizeU (LOWORD (lp), HIWORD (lp)));
			invalidate ();
			return 0;

		case WM_DPICHANGED_AFTERPARENT: invalidate (); return 0;

		case WM_TIMER:
			if (wp == kTimerId)
			{
				tick ();
				return 0;
			}
			break;

		case WM_MOUSEMOVE: trackMouse (lp); return 0;

		case WM_MOUSELEAVE:
			hover_ = false;
			trackingLeave_ = false;
			return 0;

		case WM_LBUTTONDOWN: SetFocus (hwnd_); return 0; // ホイールとキーを受け取れるように

		case WM_MOUSEWHEEL:
		{
			const float notches = static_cast<float> (GET_WHEEL_DELTA_WPARAM (wp)) / WHEEL_DELTA;
			onWheelNotches (notches, (GET_KEYSTATE_WPARAM (wp) & MK_CONTROL) != 0,
			                (GET_KEYSTATE_WPARAM (wp) & MK_SHIFT) != 0);
			return 0;
		}

		case WM_KEYDOWN:
			if (onKey (static_cast<wchar_t> (wp), GetKeyState (VK_CONTROL) < 0, GetKeyState (VK_SHIFT) < 0))
				return 0;
			break;

		case WM_GETDLGCODE: return DLGC_WANTALLKEYS;

		default: break;
	}
	return DefWindowProcW (hwnd_, msg, wp, lp);
}

void D2DView::tick ()
{
	LARGE_INTEGER now;
	QueryPerformanceCounter (&now);
	const double dt = static_cast<double> (now.QuadPart - lastTick_.QuadPart) / qpcFreq_.QuadPart;
	lastTick_ = now;
	onFrame (dt);
	invalidate ();
}

void D2DView::invalidate ()
{
	if (hwnd_)
		InvalidateRect (hwnd_, nullptr, FALSE);
}

float D2DView::dpiScale () const
{
	UINT dpi = hwnd_ ? GetDpiForWindow (hwnd_) : 96;
	if (dpi == 0)
		dpi = 96;
	return static_cast<float> (dpi) / 96.0f;
}

float D2DView::widthDip () const
{
	RECT rc = {};
	if (hwnd_)
		GetClientRect (hwnd_, &rc);
	return (rc.right - rc.left) / dpiScale ();
}

float D2DView::heightDip () const
{
	RECT rc = {};
	if (hwnd_)
		GetClientRect (hwnd_, &rc);
	return (rc.bottom - rc.top) / dpiScale ();
}

//------------------------------------------------------------------------------
// Direct2D
//------------------------------------------------------------------------------
void D2DView::createTextFormats ()
{
	if (!dwFactory_)
		return;
	auto make = [this] (float size, DWRITE_FONT_WEIGHT weight, ComPtr<IDWriteTextFormat>& out) {
		dwFactory_->CreateTextFormat (L"Segoe UI", nullptr, weight, DWRITE_FONT_STYLE_NORMAL,
		                              DWRITE_FONT_STRETCH_NORMAL, size, L"ja-jp", out.ReleaseAndGetAddressOf ());
		if (out)
		{
			out->SetParagraphAlignment (DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
			out->SetWordWrapping (DWRITE_WORD_WRAPPING_NO_WRAP);
		}
	};
	make (12.0f, DWRITE_FONT_WEIGHT_NORMAL, labelFormat_);
	make (16.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD, readoutFormat_);
	make (15.0f, DWRITE_FONT_WEIGHT_NORMAL, messageFormat_);
}

bool D2DView::createDeviceResources ()
{
	if (rt_)
		return true;
	if (!d2dFactory_ || !hwnd_)
		return false;

	RECT rc;
	GetClientRect (hwnd_, &rc);
	const float dpi = 96.0f * dpiScale ();
	D2D1_RENDER_TARGET_PROPERTIES props =
	    D2D1::RenderTargetProperties (D2D1_RENDER_TARGET_TYPE_DEFAULT, D2D1::PixelFormat (), dpi, dpi);
	// IMMEDIATELY: 垂直同期を待たない(ホストの UI スレッドを止めないため)
	D2D1_HWND_RENDER_TARGET_PROPERTIES hprops = D2D1::HwndRenderTargetProperties (
	    hwnd_, D2D1::SizeU (rc.right - rc.left, rc.bottom - rc.top), D2D1_PRESENT_OPTIONS_IMMEDIATELY);
	if (FAILED (d2dFactory_->CreateHwndRenderTarget (props, hprops, rt_.GetAddressOf ())))
		return false;
	rt_->CreateSolidColorBrush (Theme::Label, brush_.GetAddressOf ());
	if (!brush_)
		return false;
	onCreateResources ();
	return true;
}

void D2DView::discardDeviceResources ()
{
	onDiscardResources ();
	brush_.Reset ();
	rt_.Reset ();
}

void D2DView::render ()
{
	if (!createDeviceResources ())
		return;
	const float dpi = 96.0f * dpiScale ();
	rt_->SetDpi (dpi, dpi);
	rt_->BeginDraw ();
	rt_->SetTransform (D2D1::Matrix3x2F::Identity ());
	rt_->Clear (Theme::Background);
	draw ();
	const HRESULT hr = rt_->EndDraw ();
	if (hr == static_cast<HRESULT> (D2DERR_RECREATE_TARGET))
		discardDeviceResources ();
}

D2DView::ComPtr<ID2D1LinearGradientBrush> D2DView::makeVerticalGradient (const D2D1_COLOR_F& top,
                                                                        const D2D1_COLOR_F& bottom)
{
	ComPtr<ID2D1LinearGradientBrush> out;
	if (!rt_)
		return out;
	D2D1_GRADIENT_STOP stops[2] = {{0.0f, top}, {1.0f, bottom}};
	ComPtr<ID2D1GradientStopCollection> coll;
	if (SUCCEEDED (rt_->CreateGradientStopCollection (stops, 2, coll.GetAddressOf ())))
	{
		rt_->CreateLinearGradientBrush (D2D1::LinearGradientBrushProperties (D2D1::Point2F (0, 0), D2D1::Point2F (0, 1)),
		                                coll.Get (), out.GetAddressOf ());
	}
	return out;
}

void D2DView::drawText (const wchar_t* text, float x0, float y0, float x1, float y1, IDWriteTextFormat* format,
                        DWRITE_TEXT_ALIGNMENT align, const D2D1_COLOR_F& color)
{
	if (!format || !rt_)
		return;
	format->SetTextAlignment (align);
	brush_->SetColor (color);
	rt_->DrawText (text, static_cast<UINT32> (std::wcslen (text)), format, D2D1::RectF (x0, y0, x1, y1),
	               brush_.Get ());
}

void D2DView::strokePolyline (const std::vector<D2D1_POINT_2F>& pts, const D2D1_COLOR_F& color, float width)
{
	if (pts.size () < 2 || !rt_)
		return;
	ComPtr<ID2D1PathGeometry> geo;
	if (FAILED (d2dFactory_->CreatePathGeometry (geo.GetAddressOf ())))
		return;
	ComPtr<ID2D1GeometrySink> sink;
	if (FAILED (geo->Open (sink.GetAddressOf ())))
		return;
	sink->BeginFigure (pts[0], D2D1_FIGURE_BEGIN_HOLLOW);
	sink->AddLines (pts.data () + 1, static_cast<UINT32> (pts.size () - 1));
	sink->EndFigure (D2D1_FIGURE_END_OPEN);
	sink->Close ();
	brush_->SetColor (color);
	rt_->DrawGeometry (geo.Get (), brush_.Get (), width);
}

void D2DView::fillUnder (const std::vector<D2D1_POINT_2F>& pts, float baseY, ID2D1Brush* fill)
{
	if (pts.size () < 2 || !rt_ || !fill)
		return;
	ComPtr<ID2D1PathGeometry> geo;
	if (FAILED (d2dFactory_->CreatePathGeometry (geo.GetAddressOf ())))
		return;
	ComPtr<ID2D1GeometrySink> sink;
	if (FAILED (geo->Open (sink.GetAddressOf ())))
		return;
	sink->BeginFigure (D2D1::Point2F (pts.front ().x, baseY), D2D1_FIGURE_BEGIN_FILLED);
	sink->AddLines (pts.data (), static_cast<UINT32> (pts.size ()));
	sink->AddLine (D2D1::Point2F (pts.back ().x, baseY));
	sink->EndFigure (D2D1_FIGURE_END_CLOSED);
	sink->Close ();
	rt_->FillGeometry (geo.Get (), fill);
}

void D2DView::fillRect (const D2D1_RECT_F& r, const D2D1_COLOR_F& color)
{
	brush_->SetColor (color);
	rt_->FillRectangle (r, brush_.Get ());
}

void D2DView::line (float x0, float y0, float x1, float y1, const D2D1_COLOR_F& color, float width)
{
	brush_->SetColor (color);
	rt_->DrawLine (D2D1::Point2F (x0, y0), D2D1::Point2F (x1, y1), brush_.Get (), width);
}

} // namespace Madoi

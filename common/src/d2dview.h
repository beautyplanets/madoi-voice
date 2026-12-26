// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#pragma once

#include "theme.h"
#include "util.h"

#include "public.sdk/source/common/pluginview.h"
#include "pluginterfaces/gui/iplugviewcontentscalesupport.h"

#include <windows.h>
#include <d2d1.h>
#include <dwrite.h>
#include <wrl/client.h>

#include <vector>

namespace Madoi {

//------------------------------------------------------------------------------
// プラグイン画面の土台。VSTGUI は使わず、子ウィンドウ + Direct2D / DirectWrite で描く。
//  - 座標は DIP(96dpi 換算)。レンダーターゲットにウィンドウの DPI を設定する
//  - 約 60fps のタイマーで onFrame → 再描画
//  - ホストの拡大率(setContentScaleFactor)とサイズ変更に対応
// 派生クラスは draw() を実装し、マウス等は handleMessage を上書きして処理する
// (処理しないメッセージは D2DView::handleMessage に回す)。
//------------------------------------------------------------------------------
class D2DView : public Steinberg::CPluginView, public Steinberg::IPlugViewContentScaleSupport
{
public:
	template <class T>
	using ComPtr = Microsoft::WRL::ComPtr<T>;

	// 基準サイズと最小サイズ(DIP)
	D2DView (int defaultWidth, int defaultHeight, int minWidth, int minHeight);
	~D2DView () override;

	// IPlugView
	Steinberg::tresult PLUGIN_API isPlatformTypeSupported (Steinberg::FIDString type) override;
	Steinberg::tresult PLUGIN_API attached (void* parent, Steinberg::FIDString type) override;
	Steinberg::tresult PLUGIN_API removed () override;
	Steinberg::tresult PLUGIN_API onSize (Steinberg::ViewRect* newSize) override;
	Steinberg::tresult PLUGIN_API canResize () override { return Steinberg::kResultTrue; }
	Steinberg::tresult PLUGIN_API checkSizeConstraint (Steinberg::ViewRect* rect) override;
	Steinberg::tresult PLUGIN_API onWheel (float distance) override;
	Steinberg::tresult PLUGIN_API onKeyDown (Steinberg::char16 key, Steinberg::int16 keyCode,
	                                         Steinberg::int16 modifiers) override;

	// IPlugViewContentScaleSupport
	Steinberg::tresult PLUGIN_API setContentScaleFactor (ScaleFactor factor) override;

	OBJ_METHODS (D2DView, CPluginView)
	DEFINE_INTERFACES
		DEF_INTERFACE (IPlugViewContentScaleSupport)
	END_DEFINE_INTERFACES (CPluginView)
	REFCOUNT_METHODS (CPluginView)

	//--- 描画の道具(draw() の中や、部品クラスから使う) ---
	ID2D1HwndRenderTarget* rt () const { return rt_.Get (); }
	ID2D1SolidColorBrush* brush () const { return brush_.Get (); }
	ID2D1Factory* d2d () const { return d2dFactory_.Get (); }
	IDWriteTextFormat* labelFormat () const { return labelFormat_.Get (); }     // 12 DIP
	IDWriteTextFormat* readoutFormat () const { return readoutFormat_.Get (); } // 16 DIP 太め
	IDWriteTextFormat* messageFormat () const { return messageFormat_.Get (); } // 15 DIP

	void drawText (const wchar_t* text, float x0, float y0, float x1, float y1, IDWriteTextFormat* format,
	               DWRITE_TEXT_ALIGNMENT align, const D2D1_COLOR_F& color);
	void strokePolyline (const std::vector<D2D1_POINT_2F>& pts, const D2D1_COLOR_F& color, float width = 1.0f);
	// 折れ線と、その下(y = baseY)までを塗る
	void fillUnder (const std::vector<D2D1_POINT_2F>& pts, float baseY, ID2D1Brush* brush);
	void fillRect (const D2D1_RECT_F& r, const D2D1_COLOR_F& color);
	void line (float x0, float y0, float x1, float y1, const D2D1_COLOR_F& color, float width = 1.0f);
	// 縦方向のグラデーションのブラシ(onCreateResources で作る)
	ComPtr<ID2D1LinearGradientBrush> makeVerticalGradient (const D2D1_COLOR_F& top, const D2D1_COLOR_F& bottom);

	float dpiScale () const; // ピクセル / DIP
	float widthDip () const;
	float heightDip () const;
	HWND hwnd () const { return hwnd_; }
	void invalidate ();

	// 数値入力などの小さなポップアップウィンドウ用のクラス名(メッセージは handlePopupMessage に来る)
	static const wchar_t* popupClassName ();

protected:
	virtual void draw () = 0;
	virtual void onFrame (double /*dt*/) {}
	virtual void onCreateResources () {}
	virtual void onDiscardResources () {}
	virtual void onWindowDestroying () {} // ウィンドウを壊す直前(ポップアップを閉じる等)
	virtual bool onWheelNotches (float /*notches*/, bool /*ctrl*/, bool /*shift*/) { return false; }
	virtual bool onKey (wchar_t /*ch*/, bool /*ctrl*/, bool /*shift*/) { return false; }
	virtual LRESULT handleMessage (UINT msg, WPARAM wp, LPARAM lp);
	virtual LRESULT handlePopupMessage (HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);

	void destroyWindow ();

	HWND hwnd_ = nullptr;
	float contentScale_ = 1.0f;
	LARGE_INTEGER qpcFreq_ {};

	// マウス(DIP)。WM_MOUSEMOVE を派生クラスで処理する場合も、ここを更新すること
	bool hover_ = false;
	float mouseX_ = 0, mouseY_ = 0;
	bool trackingLeave_ = false;
	void trackMouse (LPARAM lp); // 位置の更新と、離脱の監視

	ComPtr<ID2D1Factory> d2dFactory_;
	ComPtr<IDWriteFactory> dwFactory_;
	ComPtr<ID2D1HwndRenderTarget> rt_;
	ComPtr<ID2D1SolidColorBrush> brush_;
	ComPtr<IDWriteTextFormat> labelFormat_;
	ComPtr<IDWriteTextFormat> readoutFormat_;
	ComPtr<IDWriteTextFormat> messageFormat_;

private:
	static LRESULT CALLBACK wndProc (HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
	static LRESULT CALLBACK popupProc (HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
	bool createWindow (HWND parent);
	bool createDeviceResources ();
	void discardDeviceResources ();
	void createTextFormats ();
	void render ();
	void tick ();

	int defaultWidth_, defaultHeight_, minWidth_, minHeight_;
	LARGE_INTEGER lastTick_ {};
};

} // namespace Madoi

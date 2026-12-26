// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#include "editorview.h"
#include "controller.h"
#include "plugids.h"
#include "filterdesign.h"
#include "presets.h"

#include "widgets.h"

#include <commctrl.h>
#include <commdlg.h>
#include <shellapi.h>

#include <windowsx.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <vector>
#include "lang.h"

using namespace Steinberg;

namespace BendEQ {

namespace {

// 色(共通の配色 Theme から)
const D2D1_COLOR_F kColGridMinor = Theme::GridMinor;
const D2D1_COLOR_F kColGridMajor = Theme::GridMajor;
const D2D1_COLOR_F kColZeroLine = Theme::ZeroLine;
const D2D1_COLOR_F kColLabel = Theme::Label;
const D2D1_COLOR_F kColLabelDim = Theme::LabelDim;
const D2D1_COLOR_F kColCursor = Theme::Cursor;
const D2D1_COLOR_F kColCurve = Theme::CurveLine;
const D2D1_COLOR_F kColPoint = Theme::Point;
const D2D1_COLOR_F kColPointHot = Theme::PointHot;
const D2D1_COLOR_F kColPointEdge = Theme::PointEdge;
const D2D1_COLOR_F kColBand = Theme::Band;

// プリセットのメニュー項目(右クリックメニューの他の項目と重ならない番号)
enum : int
{
	kPresetSave = 300,
	kPresetOpenFolder,
	kPresetLoad,
	kPresetFlat,
	kPresetBuiltinBase = 1000,
	kPresetUserBase = 2000,
	kPresetUserMax = 500,
};

constexpr float kPointRadius = 5.0f;     // DIP
constexpr float kPointRadiusHot = 6.5f;
constexpr float kHitRadius = 9.0f;       // 点を掴める距離
constexpr float kCurveHitDist = 8.0f;    // カーブ上とみなす距離

constexpr int kIdPopupHz = 101;
constexpr int kIdPopupDb = 102;
constexpr int kIdPopupQ = 103;

bool parseFrequency (const wchar_t* text, double& hz)
{
	return Madoi::parseFrequency (text, Curve::kMinHz, Curve::kMaxHz, hz);
}

bool parseDb (const wchar_t* text, double& db)
{
	return parseNumber (text, -Curve::kMaxDb, Curve::kMaxDb, db);
}

} // namespace

//------------------------------------------------------------------------------
EditorView::EditorView (Controller* controller)
: D2DView (kDefaultWidth, kDefaultHeight, kMinWidth, kMinHeight), controller_ (controller)
{
	if (controller_)
		controller_->addRef ();
}

EditorView::~EditorView ()
{
	destroyWindow (); // 派生クラスが生きているうちにポップアップも閉じる
	if (controller_)
	{
		controller_->release ();
		controller_ = nullptr;
	}
}

void EditorView::onWindowDestroying ()
{
	closePointEditor (false);
	dragIndex_ = -1;
	hoverIndex_ = -1;
}

void EditorView::onCreateResources ()
{
	plot_.createResources (*this);
}

void EditorView::onDiscardResources ()
{
	plot_.discardResources ();
}

// ホイール: 出力ノブ → バンドの Q → スペクトルの表示範囲 の順に試す
bool EditorView::onWheelNotches (float notches, bool ctrl, bool shift)
{
	computeLayout ();
	if (panel_.wheel (mouseX_, mouseY_, notches, shift, controller_))
		return true;
	if (wheelOnBand (notches, shift))
		return true;
	plot_.shiftRange (notches, ctrl);
	invalidate ();
	return true;
}

bool EditorView::onKey (wchar_t ch, bool ctrl, bool shift)
{
	return handleShortcut (ch, ctrl, shift);
}

void EditorView::drawText (const wchar_t* text, float x0, float y0, float x1, float y1,
                           IDWriteTextFormat* format, DWRITE_TEXT_ALIGNMENT align, ID2D1Brush* brush)
{
	if (!format || !rt_)
		return;
	format->SetTextAlignment (align);
	rt_->DrawText (text, static_cast<UINT32> (std::wcslen (text)), format, D2D1::RectF (x0, y0, x1, y1), brush);
}

LRESULT EditorView::handleMessage (UINT msg, WPARAM wp, LPARAM lp)
{
	switch (msg)
	{
		case WM_MOUSEMOVE:
		{
			trackMouse (lp);
			const Layout l = computeLayout ();
			if (panel_.knobDragging ())
				panel_.mouseMove (mouseY_, (wp & MK_SHIFT) != 0, controller_);
			else if (dragIndex_ >= 0)
				updateDrag (l, mouseX_, mouseY_, (wp & MK_SHIFT) != 0);
			else
				hoverIndex_ = hitTestPoint (l, mouseX_, mouseY_);
			return 0;
		}

		case WM_MOUSELEAVE:
			hover_ = false;
			hoverIndex_ = -1;
			trackingLeave_ = false;
			return 0;

		case WM_LBUTTONDOWN:
		{
			SetFocus (hwnd_); // ホイールとキーを受け取れるように
			trackMouse (lp);
			const Layout l = computeLayout ();
			// 出力パネル(ノブ / クリップ表示)
			if (panel_.mouseDown (mouseX_, mouseY_, controller_))
			{
				if (panel_.knobDragging ())
					SetCapture (hwnd_);
				return 0;
			}
			// 凡例の「EQ 前」をクリック → 表示の切り替え
			if (plot_.legendClick (mouseX_, mouseY_))
			{
				invalidate ();
				return 0;
			}
			// 左の目盛りをクリック → EQ の表示範囲を切り替え(±30 → ±18 → ±12)
			if (mouseX_ < l.left && mouseY_ >= l.top && mouseY_ <= l.bottom)
			{
				eqRange_ = eqRange_ > 20.0f ? 18.0f : (eqRange_ > 15.0f ? 12.0f : 30.0f);
				invalidate ();
				return 0;
			}
			// プリセットのボタン
			if (controller_ && inRect (presetRect (l), mouseX_, mouseY_))
			{
				showPresetMenu ();
				return 0;
			}
			// A / B / コピー
			for (int k = 0; k < 3; ++k)
			{
				if (controller_ && inRect (abRect (l, k), mouseX_, mouseY_))
				{
					if (k < 2)
						controller_->setActiveSlot (k);
					else
						controller_->copyActiveToOther ();
					invalidate ();
					return 0;
				}
			}
			int hit = hitTestPoint (l, mouseX_, mouseY_);
			// これから編集する(点を掴む / 追加する)ので、元に戻す用に今の状態を記録
			if (controller_ && (hit >= 0 || nearCurve (l, mouseX_, mouseY_)))
				controller_->pushUndo ();
			// カーブ上をクリック → その位置(カーブ上)に点を追加して、そのまま掴む
			if (hit < 0 && controller_ && nearCurve (l, mouseX_, mouseY_))
			{
				Curve c = controller_->curve ();
				const double hz = xToFreq (l, mouseX_);
				const int index = c.insert (hz, c.splineAt (hz)); // 形は変えずに点だけ増やす
				if (index >= 0)
				{
					controller_->setCurve (c);
					hit = index;
				}
			}
			if (hit >= 0)
				beginDrag (l, hit, mouseX_, mouseY_);
			return 0;
		}

		case WM_LBUTTONUP:
			if (panel_.mouseUp (controller_) && GetCapture () == hwnd_)
				ReleaseCapture ();
			if (dragIndex_ >= 0)
				endDrag ();
			return 0;

		case WM_CAPTURECHANGED:
			dragIndex_ = -1; // 別のウィンドウにキャプチャを取られた
			panel_.cancelDrag (controller_);
			return 0;

		case WM_RBUTTONUP:
			// 右クリックでメニュー
			if (dragIndex_ < 0 && !panel_.knobDragging ())
				showContextMenu ();
			return 0;

		case WM_LBUTTONDBLCLK:
		{
			const Layout l = computeLayout ();
			// ノブをダブルクリック → 0dB
			if (panel_.doubleClick (mouseX_, mouseY_, controller_))
				return 0;
			// 右の目盛り部分をダブルクリックで、スペクトルの表示範囲を初期値に戻す
			if (mouseX_ >= l.right && mouseX_ < l.panelLeft)
			{
				plot_.resetRange ();
				invalidate ();
				return 0;
			}
			// 点 / バンドをダブルクリック → 削除(端点は 0dB に戻す)
			const int hit = hitTestPoint (l, mouseX_, mouseY_);
			if (hit >= 0)
			{
				endDrag ();
				deletePoint (hit);
			}
			return 0;
		}

		case WM_SETCURSOR:
			if (LOWORD (lp) == HTCLIENT)
			{
				const Layout l = computeLayout ();
				LPCWSTR id = IDC_ARROW;
				if (panel_.knobDragging () || panel_.hitKnob (mouseX_, mouseY_))
					id = IDC_SIZENS;
				else if (dragIndex_ >= 0 || hitTestPoint (l, mouseX_, mouseY_) >= 0)
					id = IDC_SIZEALL;
				else if (nearCurve (l, mouseX_, mouseY_))
					id = IDC_HAND;
				SetCursor (LoadCursorW (nullptr, id));
				return TRUE;
			}
			break;

		default: break;
	}
	return D2DView::handleMessage (msg, wp, lp);
}

void EditorView::onFrame (double dt)
{
	computeLayout ();
	SharedState* s = controller_ ? controller_->shared () : nullptr;
	plot_.update (dt, s);
	panel_.update (dt, s, controller_ && controller_->clipAutoClear ());
	respAge_ += dt;
	updateResponse ();
}

//------------------------------------------------------------------------------
// 配置と座標変換(グラフ領域はスペクトル表示の部品 plot_ と共有)
//------------------------------------------------------------------------------
EditorView::Layout EditorView::computeLayout () const
{
	Layout l;
	l.width = widthDip ();
	l.height = heightDip ();
	l.left = 44.0f;
	l.top = 32.0f;
	l.panelLeft = l.width - OutputPanel::kWidth;
	l.right = l.panelLeft - 52.0f;
	l.bottom = l.height - 28.0f;
	if (l.right < l.left + 10.0f)
		l.right = l.left + 10.0f;
	if (l.bottom < l.top + 10.0f)
		l.bottom = l.top + 10.0f;
	plot_.setRect (l.left, l.top, l.right, l.bottom);
	panel_.setBounds (l.panelLeft, l.width, l.top, l.bottom, l.height);
	return l;
}

float EditorView::freqToX (const Layout& /*l*/, double hz) const
{
	return plot_.freqToX (hz);
}

double EditorView::xToFreq (const Layout& /*l*/, float x) const
{
	return plot_.xToFreq (x);
}

float EditorView::specDbToY (const Layout& /*l*/, float db) const
{
	return plot_.specDbToY (db);
}

float EditorView::yToSpecDb (const Layout& /*l*/, float y) const
{
	return plot_.yToSpecDb (y);
}

float EditorView::yToEqDb (const Layout& l, float y) const
{
	return eqRange_ - (y - l.top) / l.plotH () * (2.0f * eqRange_);
}

//------------------------------------------------------------------------------
// 描画
//------------------------------------------------------------------------------
void EditorView::draw ()
{
	const Layout l = computeLayout ();

	plot_.drawBackground (*this);
	plot_.drawFreqGrid (*this);
	drawEqAxis (l);
	plot_.drawSpecAxis (*this, l.panelLeft - 2.0f);

	rt_->PushAxisAlignedClip (D2D1::RectF (l.left, l.top, l.right, l.bottom), D2D1_ANTIALIAS_MODE_ALIASED);
	plot_.drawSpectra (*this);

	// EQ の 0dB 線
	const float y0 = l.top + l.plotH () * 0.5f;
	line (l.left, y0, l.right, y0, kColZeroLine);

	if (hover_ && dragIndex_ < 0 && plot_.contains (mouseX_, mouseY_))
		line (mouseX_, l.top, mouseX_, l.bottom, kColCursor);
	drawResponse (l);
	drawCurve (l);
	rt_->PopAxisAlignedClip ();

	// 点はグラフの外にはみ出してもよい(両端の点が半分隠れないように、クリップの外で描く)
	drawPoints (l);
	plot_.drawFrame (*this);

	if (controller_)
	{
		wchar_t buf[200];
		swprintf (buf, 200, Madoi::tr (L"プリセット: %ls  ▼", L"Preset: %ls  ▼"), controller_->presetDisplayName ().c_str ());
		drawButton (*this, presetRect (l), buf, false);
	}
	drawReadout (l);
	plot_.drawLegend (*this, Madoi::tr (L"EQ後", L"Post-EQ"), Madoi::tr (L"EQ前", L"Pre-EQ"));
	panel_.draw (*this, controller_ ? controller_->outputGainDb () : 0.0);
	drawAB (l);

	if (!controller_ || !controller_->shared ())
		Madoi::D2DView::drawText (Madoi::tr (L"音声入力を待っています", L"Waiting for audio input"), l.left, l.top, l.right, l.bottom, messageFormat_.Get (),
		                          DWRITE_TEXT_ALIGNMENT_CENTER, kColLabelDim);
}

// 左: EQ ゲイン(表示範囲 ±eqRange_。±12 のときは 3dB ごと、それ以外は 6dB ごと)
void EditorView::drawEqAxis (const Layout& l)
{
	wchar_t buf[32];
	const int range = static_cast<int> (eqRange_ + 0.5f);
	const int eqStep = range <= 12 ? 3 : 6;
	for (int db = -range; db <= range; db += eqStep)
	{
		const float y = l.top + (eqRange_ - db) / (2.0f * eqRange_) * l.plotH ();
		if (db != 0)
			line (l.left, y, l.right, y, kColGridMinor);
		swprintf (buf, 32, L"%d", db);
		Madoi::D2DView::drawText (buf, 0.0f, y - 10.0f, l.left - 6.0f, y + 10.0f, labelFormat_.Get (),
		                          DWRITE_TEXT_ALIGNMENT_TRAILING, kColLabel);
	}
}

// 上部の読み取り表示: 周波数 / EQ ゲイン(マウスの高さ)/ 音名とセント / スペクトルの dB(マウスの高さ)
// 上部の読み取り表示: 周波数 / EQ ゲイン(マウスの高さ)/ 音名とセント / スペクトルの dB(マウスの高さ)
void EditorView::drawReadout (const Layout& l)
{
	// 点を掴んでいる / 点に乗っているときはその点の値、それ以外はマウス位置の値
	const int pi = (dragIndex_ >= 0) ? dragIndex_ : hoverIndex_;
	const bool onPoint = controller_ && pi >= 0 && pi < handleCount ();
	if (!onPoint &&
	    (!hover_ || mouseX_ < l.left || mouseX_ > l.right || mouseY_ < l.top || mouseY_ > l.bottom))
		return;

	double hz;
	float eqDb, specDb;
	if (onPoint)
	{
		double db = 0.0;
		handleValue (pi, hz, db);
		eqDb = static_cast<float> (db);
		specDb = yToSpecDb (l, eqDbToY (l, db));
	}
	else
	{
		hz = xToFreq (l, mouseX_);
		eqDb = yToEqDb (l, mouseY_);
		specDb = yToSpecDb (l, mouseY_);
	}

	wchar_t freq[32], buf[96];
	formatFreq (freq, 32, hz);
	brush_->SetColor (kColLabel);

	// 左上のプリセットのボタンより右に並べる
	const float y0 = 2.0f, y1 = l.top - 2.0f;
	const float x0 = presetRect (l).right + 12.0f;
	const float specX = l.right - 110.0f;
	swprintf (buf, 96, L"%ls   %+.1f dB", freq, eqDb);
	drawText (buf, x0, y0, std::min (x0 + 170.0f, specX), y1, readoutFormat_.Get (),
	          DWRITE_TEXT_ALIGNMENT_LEADING, brush_.Get ());

	// 音名は間に余裕があるときだけ(狭い画面では省く)
	if (specX - (x0 + 170.0f) >= 140.0f)
	{
		formatNote (buf, 96, hz, true);
		drawText (buf, x0 + 170.0f, y0, specX, y1, readoutFormat_.Get (), DWRITE_TEXT_ALIGNMENT_CENTER,
		          brush_.Get ());
	}

	swprintf (buf, 96, L"%.1f dB", specDb);
	drawText (buf, specX, y0, l.right - 8.0f, y1, readoutFormat_.Get (), DWRITE_TEXT_ALIGNMENT_TRAILING,
	          brush_.Get ());
}

float EditorView::eqDbToY (const Layout& l, double db) const
{
	return l.top + static_cast<float> ((eqRange_ - db) / (2.0 * eqRange_)) * l.plotH ();
}

// ハンドル(画面上でつまめる印)の番号: 0〜点数-1 が自由な点、それ以降がバンド
int EditorView::handleCount () const
{
	if (!controller_)
		return 0;
	return controller_->curve ().size () + controller_->curve ().bandCount ();
}

bool EditorView::handleIsBand (int h) const
{
	return controller_ && h >= controller_->curve ().size ();
}

int EditorView::handleBand (int h) const
{
	return controller_ ? h - controller_->curve ().size () : -1;
}

// 表示・読み取り用の周波数と dB。
//  自由な点: カーブ全体の値(点はいつもカーブの上にある)
//  ピーキング: ゲイン / シェルフ: ゲインの半分(肩の位置)/ HPF・LPF: その周波数でのカーブの値
void EditorView::handleValue (int h, double& hz, double& db) const
{
	const Curve& c = controller_->curve ();
	if (!handleIsBand (h))
	{
		hz = c.point (h).hz;
		db = c.evaluate (hz);
		return;
	}
	const Band& b = c.band (handleBand (h));
	hz = b.hz;
	switch (b.type)
	{
		case BandType::Peak: db = b.db; break;
		case BandType::LowShelf:
		case BandType::HighShelf: db = b.db * 0.5; break;
		default: db = c.evaluate (b.hz); break;
	}
}

D2D1_POINT_2F EditorView::handlePos (const Layout& l, int h) const
{
	double hz = 0.0, db = 0.0;
	handleValue (h, hz, db);
	db = std::max (-static_cast<double> (eqRange_) - 1.0, std::min (static_cast<double> (eqRange_) + 1.0, db));
	return D2D1::Point2F (freqToX (l, hz), eqDbToY (l, db));
}

// 一番近いハンドル(kHitRadius 以内)の番号。無ければ -1
int EditorView::hitTestPoint (const Layout& l, float x, float y) const
{
	int best = -1;
	float bestD2 = kHitRadius * kHitRadius;
	const int n = handleCount ();
	for (int i = 0; i < n; ++i)
	{
		const D2D1_POINT_2F p = handlePos (l, i);
		const float dx = p.x - x, dy = p.y - y;
		const float d2 = dx * dx + dy * dy;
		if (d2 <= bestD2)
		{
			best = i;
			bestD2 = d2;
		}
	}
	return best;
}

bool EditorView::nearCurve (const Layout& l, float x, float y) const
{
	if (!controller_ || x < l.left || x > l.right || y < l.top - kCurveHitDist ||
	    y > l.bottom + kCurveHitDist)
		return false;
	const float cy = eqDbToY (l, controller_->curve ().evaluate (xToFreq (l, x)));
	return std::fabs (cy - y) <= kCurveHitDist;
}

void EditorView::beginDrag (const Layout& l, int index, float mx, float my)
{
	if (!controller_)
		return;
	const D2D1_POINT_2F p = handlePos (l, index);
	grabDX_ = p.x - mx;
	grabDY_ = p.y - my;
	dragVX_ = mx;
	dragVY_ = my;
	lastMX_ = mx;
	lastMY_ = my;
	dragIndex_ = index;
	hoverIndex_ = index;
	SetCapture (hwnd_);
}

// Shift を押している間は、カーソルの動きの 1/10 だけ動かす
void EditorView::updateDrag (const Layout& l, float mx, float my, bool fine)
{
	if (!controller_ || dragIndex_ < 0 || dragIndex_ >= handleCount ())
		return;
	const float k = fine ? 0.1f : 1.0f;
	dragVX_ += (mx - lastMX_) * k;
	dragVY_ += (my - lastMY_) * k;
	lastMX_ = mx;
	lastMY_ = my;

	const double hz = xToFreq (l, dragVX_ + grabDX_);
	const double yDb = yToEqDb (l, dragVY_ + grabDY_);
	Curve c = controller_->curve ();
	if (!handleIsBand (dragIndex_))
	{
		// 自由な点: カーブ全体がカーソルの高さになるように、バンドの分を差し引いて置く
		c.move (dragIndex_, hz, c.point (dragIndex_).db);
		const double actualHz = c.point (dragIndex_).hz;
		c.move (dragIndex_, actualHz, yDb - c.bandSum (actualHz));
	}
	else
	{
		const int bi = handleBand (dragIndex_);
		Band b = c.band (bi);
		b.hz = hz;
		if (b.type == BandType::Peak)
			b.db = yDb;
		else if (b.type == BandType::LowShelf || b.type == BandType::HighShelf)
			b.db = yDb * 2.0;
		c.setBand (bi, b);
	}
	controller_->setCurve (c);
	InvalidateRect (hwnd_, nullptr, FALSE);
}

void EditorView::endDrag ()
{
	dragIndex_ = -1; // 先に消す(ReleaseCapture で WM_CAPTURECHANGED が来るため)
	if (GetCapture () == hwnd_)
		ReleaseCapture ();
}

// 自由な点・バンドを削除。両端の点は 0dB に戻す
void EditorView::deletePoint (int index)
{
	if (!controller_ || index < 0 || index >= handleCount ())
		return;
	Curve c = controller_->curve ();
	controller_->pushUndo ();
	if (handleIsBand (index))
		c.removeBand (handleBand (index));
	else if (c.isEndpoint (index))
		c.move (index, c.point (index).hz, 0.0);
	else
		c.remove (index);
	controller_->setCurve (c);
	hoverIndex_ = -1;
	InvalidateRect (hwnd_, nullptr, FALSE);
}

// 0dB にする: 自由な点はその位置のカーブ全体を 0dB に、ピーキング / シェルフはゲインを 0 に
void EditorView::zeroHandle (int index)
{
	if (!controller_ || index < 0 || index >= handleCount ())
		return;
	controller_->pushUndo ();
	Curve c = controller_->curve ();
	if (handleIsBand (index))
	{
		Band b = c.band (handleBand (index));
		b.db = 0.0;
		c.setBand (handleBand (index), b);
	}
	else
	{
		const double hz = c.point (index).hz;
		c.move (index, hz, -c.bandSum (hz));
	}
	controller_->setCurve (c);
}

// 種類の変更。type < 0 なら自由な点、それ以外は BandType
void EditorView::changeHandleType (int index, int type)
{
	if (!controller_ || index < 0 || index >= handleCount ())
		return;
	Curve c = controller_->curve ();
	double hz = 0.0, db = 0.0;
	handleValue (index, hz, db);

	if (handleIsBand (index))
	{
		const int bi = handleBand (index);
		Band b = c.band (bi);
		if (type < 0)
		{
			// バンド → 自由な点: 形が大きく変わらないよう、今のカーブの高さで点を置く
			const double total = c.evaluate (b.hz);
			c.removeBand (bi);
			if (c.insert (b.hz, total - c.bandSum (b.hz)) < 0)
			{
				MessageBeep (MB_OK);
				return;
			}
		}
		else
		{
			if (static_cast<int> (b.type) == type)
				return;
			b.type = static_cast<BandType> (type);
			if (b.isFilter ())
				b.db = 0.0;
			else if (b.db == 0.0)
				b.db = 3.0; // 0dB のままだと何も起きないので、少しだけ効かせておく
			c.setBand (bi, b);
		}
	}
	else
	{
		if (type < 0 || c.isEndpoint (index))
			return;
		// 自由な点 → バンド: 点を消して、同じ周波数にバンドを置く
		Band b;
		b.type = static_cast<BandType> (type);
		b.hz = hz;
		b.db = db; // 点の高さをそのままゲインに
		b.q = (b.type == BandType::Peak) ? 1.41 : 0.71;
		b.slope = 12;
		c.remove (index);
		if (c.addBand (b) < 0)
		{
			MessageBeep (MB_OK);
			return;
		}
	}
	controller_->pushUndo ();
	controller_->setCurve (c);
	hoverIndex_ = -1;
	InvalidateRect (hwnd_, nullptr, FALSE);
}

// バンドの上でホイール: ピーキング / シェルフは Q(1 目盛りで約 9%、Shift で細かく)、
// HPF / LPF は傾き(6dB/oct ずつ)
bool EditorView::wheelOnBand (float notches, bool fine)
{
	if (!controller_ || dragIndex_ >= 0 || hoverIndex_ < 0 || hoverIndex_ >= handleCount () ||
	    !handleIsBand (hoverIndex_))
		return false;
	// 連続したホイール操作は「元に戻す」1 回分にまとめる
	LARGE_INTEGER now;
	QueryPerformanceCounter (&now);
	const double since = static_cast<double> (now.QuadPart - lastWheelEdit_.QuadPart) / qpcFreq_.QuadPart;
	if (since > 1.0 || wheelEditHandle_ != hoverIndex_)
		controller_->pushUndo ();
	lastWheelEdit_ = now;
	wheelEditHandle_ = hoverIndex_;

	Curve c = controller_->curve ();
	const int bi = handleBand (hoverIndex_);
	Band b = c.band (bi);
	if (b.isFilter ())
	{
		const int dir = notches > 0 ? 1 : (notches < 0 ? -1 : 0);
		b.slope += dir * 6;
	}
	else
	{
		const double step = fine ? 1.0 / 64.0 : 1.0 / 8.0;
		b.q *= std::pow (2.0, notches * step);
		b.q = std::round (b.q * 100.0) / 100.0;
	}
	c.setBand (bi, b);
	controller_->setCurve (c);
	InvalidateRect (hwnd_, nullptr, FALSE);
	return true;
}

void EditorView::drawCurve (const Layout& l)
{
	if (!controller_)
		return;
	const Curve& c = controller_->curve ();
	const int n = std::max (2, static_cast<int> (l.plotW () / 2.0f) + 1);
	std::vector<D2D1_POINT_2F> pts (n);
	const float lowY = eqDbToY (l, -eqRange_ - 2.0);
	for (int i = 0; i < n; ++i)
	{
		const double t = static_cast<double> (i) / (n - 1);
		const float y = std::min (lowY, eqDbToY (l, c.evaluateT (t)));
		pts[i] = D2D1::Point2F (l.left + static_cast<float> (t) * l.plotW (), y);
	}
	strokePolyline (pts, kColCurve, 2.0f);
}

const wchar_t* EditorView::bandTypeName (int type)
{
	switch (type)
	{
		case 0: return Madoi::tr (L"ピーキング", L"Peaking");
		case 1: return Madoi::tr (L"ローシェルフ", L"Low shelf");
		case 2: return Madoi::tr (L"ハイシェルフ", L"High shelf");
		case 3: return L"HPF";
		case 4: return L"LPF";
		default: return Madoi::tr (L"自由な点", L"Free point");
	}
}

void EditorView::drawPoints (const Layout& l)
{
	if (!controller_)
		return;
	const Curve& c = controller_->curve ();
	const int n = handleCount ();
	for (int i = 0; i < n; ++i)
	{
		const bool hot = (i == dragIndex_) || (dragIndex_ < 0 && i == hoverIndex_);
		const float r = hot ? kPointRadiusHot : kPointRadius;
		const D2D1_POINT_2F p = handlePos (l, i);
		if (!handleIsBand (i))
		{
			const D2D1_ELLIPSE e = D2D1::Ellipse (p, r, r);
			brush_->SetColor (hot ? kColPointHot : kColPoint);
			rt_->FillEllipse (e, brush_.Get ());
			brush_->SetColor (kColPointEdge);
			rt_->DrawEllipse (e, brush_.Get (), 1.0f);
		}
		else
		{
			// バンドは菱形
			const float d = r * 1.35f;
			const D2D1_POINT_2F q[4] = {{p.x, p.y - d}, {p.x + d, p.y}, {p.x, p.y + d}, {p.x - d, p.y}};
			std::vector<D2D1_POINT_2F> poly (q, q + 4);
			ComPtr<ID2D1PathGeometry> geo;
			if (SUCCEEDED (d2dFactory_->CreatePathGeometry (geo.GetAddressOf ())))
			{
				ComPtr<ID2D1GeometrySink> sink;
				if (SUCCEEDED (geo->Open (sink.GetAddressOf ())))
				{
					sink->BeginFigure (q[0], D2D1_FIGURE_BEGIN_FILLED);
					sink->AddLines (q + 1, 3);
					sink->EndFigure (D2D1_FIGURE_END_CLOSED);
					sink->Close ();
					brush_->SetColor (hot ? kColPointHot : kColBand);
					rt_->FillGeometry (geo.Get (), brush_.Get ());
					brush_->SetColor (kColPointEdge);
					rt_->DrawGeometry (geo.Get (), brush_.Get (), 1.0f);
				}
			}
		}
	}

	// 掴んでいる / カーソルが乗っているハンドルの横に、値を出す
	const int hot = (dragIndex_ >= 0) ? dragIndex_ : hoverIndex_;
	if (hot < 0 || hot >= n)
		return;
	double hz = 0.0, db = 0.0;
	handleValue (hot, hz, db);
	wchar_t freq[32], note[32], text[160];
	formatFreq (freq, 32, hz);
	formatNote (note, 32, hz, false);
	if (!handleIsBand (hot))
	{
		swprintf (text, 160, L"%ls   %+.1f dB   %ls", freq, db, note);
	}
	else
	{
		const Band& b = c.band (handleBand (hot));
		const wchar_t* name = bandTypeName (static_cast<int> (b.type));
		if (b.isFilter ())
			swprintf (text, 160, L"%ls  %ls  %d dB/oct   %ls", name, freq, b.slope, note);
		else
			swprintf (text, 160, L"%ls  %ls  %+.1f dB  Q %.2f   %ls", name, freq, b.db, b.q, note);
	}

	const float w = handleIsBand (hot) ? 270.0f : 190.0f, h = 20.0f, gap = 12.0f;
	const D2D1_POINT_2F hp = handlePos (l, hot);
	float x0 = hp.x + gap;
	if (x0 + w > l.right)
		x0 = hp.x - gap - w; // 右端に近ければ左側に出す
	if (x0 < l.left)
		x0 = l.left;
	float y0 = hp.y - gap - h;
	if (y0 < l.top)
		y0 = hp.y + gap; // 上端に近ければ下側に出す
	const D2D1_ROUNDED_RECT box = {D2D1::RectF (x0, y0, x0 + w, y0 + h), 4.0f, 4.0f};
	brush_->SetColor (D2D1::ColorF (0.0f, 0.0f, 0.0f, 0.70f));
	rt_->FillRoundedRectangle (box, brush_.Get ());
	brush_->SetColor (kColPointHot);
	rt_->DrawRoundedRectangle (box, brush_.Get (), 1.0f);
	brush_->SetColor (kColLabel);
	drawText (text, x0, y0, x0 + w, y0 + h, labelFormat_.Get (), DWRITE_TEXT_ALIGNMENT_CENTER,
	          brush_.Get ());
}

//------------------------------------------------------------------------------
// ショートカット(Ctrl+Z: 元に戻す、Ctrl+Y / Ctrl+Shift+Z: やり直し)
//------------------------------------------------------------------------------
bool EditorView::handleShortcut (wchar_t ch, bool ctrl, bool shift)
{
	if (!ctrl || !controller_ || dragIndex_ >= 0 || panel_.knobDragging ())
		return false;
	bool done = false;
	if (ch == L'Z' && !shift)
		done = controller_->undo ();
	else if (ch == L'Y' || (ch == L'Z' && shift))
		done = controller_->redo ();
	else
		return false;
	if (!done)
		MessageBeep (MB_OK);
	hoverIndex_ = -1;
	invalidate ();
	return true;
}

//------------------------------------------------------------------------------
// 右クリックメニュー
//------------------------------------------------------------------------------
void EditorView::showContextMenu ()
{
	if (!controller_)
		return;
	const Layout l = computeLayout ();
	const int hit = hitTestPoint (l, mouseX_, mouseY_);
	const bool inPlot = mouseX_ >= l.left && mouseX_ <= l.right && mouseY_ >= l.top &&
	                    mouseY_ <= l.bottom;
	const Curve& cur = controller_->curve ();

	enum
	{
		kCmdEdit = 1,
		kCmdZero,
		kCmdDelete,
		kCmdAddPoint,
		kCmdUndo = 10,
		kCmdRedo,
		kCmdFlat = 20,
		kCmdShowInput = 30,
		kCmdShowResponse,
		kCmdRange12 = 40,
		kCmdRange18,
		kCmdRange30,
		kCmdClipAuto = 50,
		kCmdTypeBase = 100,    // 100: 自由な点、101〜105: BandType 0〜4
		kCmdAddBandBase = 200, // 200〜204: BandType 0〜4
		// 300 以降はプリセット(kPreset...)
	};

	HMENU menu = CreatePopupMenu ();
	if (!menu)
		return;
	std::vector<HMENU> subs;
	auto sub = [&subs] () {
		HMENU m = CreatePopupMenu ();
		subs.push_back (m);
		return m;
	};

	if (hit >= 0)
	{
		const bool band = handleIsBand (hit);
		const bool endpoint = !band && cur.isEndpoint (hit);
		const int curType = band ? static_cast<int> (cur.band (handleBand (hit)).type) : -1;
		AppendMenuW (menu, MF_STRING, kCmdEdit, Madoi::tr (L"数値で入力...", L"Enter values..."));
		HMENU types = sub ();
		for (int t = -1; t <= 4; ++t)
		{
			UINT flags = MF_STRING | (t == curType ? MF_CHECKED : 0);
			if (endpoint && t >= 0)
				flags |= MF_GRAYED; // 両端の点は種類を変えられない
			AppendMenuW (types, flags, kCmdTypeBase + 1 + t, bandTypeName (t));
		}
		AppendMenuW (menu, MF_POPUP, reinterpret_cast<UINT_PTR> (types), Madoi::tr (L"種類", L"Type"));
		const bool filter = band && cur.band (handleBand (hit)).isFilter ();
		AppendMenuW (menu, MF_STRING | (filter ? MF_GRAYED : 0), kCmdZero, Madoi::tr (L"0 dB にする", L"Set to 0 dB"));
		AppendMenuW (menu, MF_STRING | (endpoint ? MF_GRAYED : 0), kCmdDelete, Madoi::tr (L"削除", L"Delete"));
		AppendMenuW (menu, MF_SEPARATOR, 0, nullptr);
	}
	else if (inPlot)
	{
		AppendMenuW (menu, MF_STRING, kCmdAddPoint, Madoi::tr (L"ここに点を追加", L"Add point here"));
		HMENU bands = sub ();
		for (int t = 0; t <= 4; ++t)
			AppendMenuW (bands, MF_STRING | (cur.bandCount () >= Curve::kMaxBands ? MF_GRAYED : 0),
			             kCmdAddBandBase + t, bandTypeName (t));
		AppendMenuW (menu, MF_POPUP, reinterpret_cast<UINT_PTR> (bands), Madoi::tr (L"ここにバンドを追加", L"Add band here"));
		AppendMenuW (menu, MF_SEPARATOR, 0, nullptr);
	}

	AppendMenuW (menu, MF_STRING | (controller_->canUndo () ? 0 : MF_GRAYED), kCmdUndo,
	             Madoi::tr (L"元に戻す\tCtrl+Z", L"Undo\tCtrl+Z"));
	AppendMenuW (menu, MF_STRING | (controller_->canRedo () ? 0 : MF_GRAYED), kCmdRedo,
	             Madoi::tr (L"やり直し\tCtrl+Y", L"Redo\tCtrl+Y"));
	AppendMenuW (menu, MF_SEPARATOR, 0, nullptr);

	// プリセット
	HMENU presets = sub ();
	const std::vector<std::wstring> userFiles = listUserPresets ();
	appendPresetItems (presets, userFiles, false);
	AppendMenuW (menu, MF_POPUP, reinterpret_cast<UINT_PTR> (presets), Madoi::tr (L"プリセット", L"Preset"));
	AppendMenuW (menu, MF_STRING, kCmdFlat, Madoi::tr (L"カーブを平らに戻す", L"Reset curve to flat"));
	AppendMenuW (menu, MF_SEPARATOR, 0, nullptr);

	HMENU range = sub ();
	AppendMenuW (range, MF_STRING | (eqRange_ < 15.0f ? MF_CHECKED : 0), kCmdRange12, L"±12 dB");
	AppendMenuW (range, MF_STRING | (eqRange_ >= 15.0f && eqRange_ < 20.0f ? MF_CHECKED : 0),
	             kCmdRange18, L"±18 dB");
	AppendMenuW (range, MF_STRING | (eqRange_ >= 20.0f ? MF_CHECKED : 0), kCmdRange30, L"±30 dB");
	AppendMenuW (menu, MF_POPUP, reinterpret_cast<UINT_PTR> (range), Madoi::tr (L"EQ の表示範囲", L"EQ display range"));
	AppendMenuW (menu, MF_STRING | (plot_.showInput ? MF_CHECKED : 0), kCmdShowInput,
	             Madoi::tr (L"EQ 前のスペクトルを表示", L"Show pre-EQ spectrum"));
	AppendMenuW (menu, MF_STRING | (showResponse_ ? MF_CHECKED : 0), kCmdShowResponse,
	             Madoi::tr (L"実際のフィルタ特性を表示", L"Show actual filter response"));
	AppendMenuW (menu, MF_STRING | (controller_->clipAutoClear () ? MF_CHECKED : 0), kCmdClipAuto,
	             Madoi::tr (L"クリップ表示を 5 秒で消す", L"Clear clip indicator after 5 s"));

	POINT pt;
	GetCursorPos (&pt);
	const int cmd = TrackPopupMenu (menu, TPM_RETURNCMD | TPM_RIGHTBUTTON | TPM_NONOTIFY, pt.x, pt.y,
	                                0, hwnd_, nullptr);
	DestroyMenu (menu); // サブメニューも一緒に破棄される

	if (handlePresetCommand (cmd, userFiles))
	{
		// プリセットの項目(処理済み)
	}
	else if (cmd >= kCmdAddBandBase && cmd < kCmdAddBandBase + 5)
	{
		Band b;
		b.type = static_cast<BandType> (cmd - kCmdAddBandBase);
		b.hz = xToFreq (l, mouseX_);
		b.db = b.isFilter () ? 0.0 : yToEqDb (l, mouseY_);
		if (b.type == BandType::LowShelf || b.type == BandType::HighShelf)
			b.db *= 2.0; // 菱形はゲインの半分の高さに出るので、クリックした所に来るように
		b.q = (b.type == BandType::Peak) ? 1.41 : 0.71;
		b.slope = 12;
		Curve c = controller_->curve ();
		if (c.addBand (b) >= 0)
		{
			controller_->pushUndo ();
			controller_->setCurve (c);
		}
	}
	else if (cmd >= kCmdTypeBase && cmd < kCmdTypeBase + 6)
	{
		changeHandleType (hit, cmd - kCmdTypeBase - 1);
	}
	else
	{
		switch (cmd)
		{
			case kCmdEdit: openPointEditor (hit); break;
			case kCmdZero: zeroHandle (hit); break;
			case kCmdDelete: deletePoint (hit); break;
			case kCmdAddPoint:
			{
				Curve c = controller_->curve ();
				const double hz = xToFreq (l, mouseX_);
				if (c.insert (hz, yToEqDb (l, mouseY_) - c.bandSum (hz)) >= 0)
				{
					controller_->pushUndo ();
					controller_->setCurve (c);
				}
				else
				{
					MessageBeep (MB_OK);
				}
				break;
			}
			case kCmdUndo: handleShortcut (L'Z', true, false); break;
			case kCmdRedo: handleShortcut (L'Y', true, false); break;
			case kCmdFlat: handlePresetCommand (kPresetFlat, userFiles); break;
			case kCmdShowInput: plot_.showInput = !plot_.showInput; break;
			case kCmdShowResponse: showResponse_ = !showResponse_; break;
			case kCmdRange12: eqRange_ = 12.0f; break;
			case kCmdRange18: eqRange_ = 18.0f; break;
			case kCmdRange30: eqRange_ = 30.0f; break;
			case kCmdClipAuto: controller_->setClipAutoClear (!controller_->clipAutoClear ()); break;
			default: break;
		}
	}
	hoverIndex_ = -1;
	InvalidateRect (hwnd_, nullptr, FALSE);
}

// 今のカーブをファイルに保存(保存先の既定はプリセットのフォルダ)
void EditorView::savePresetDialog ()
{
	if (!controller_)
		return;
	const std::wstring folder = presetFolder ();
	wchar_t file[MAX_PATH] = L"";
	// 今のプリセット名を初期のファイル名にする(使えない文字は _ に)
	std::wstring name = controller_->presetName ();
	if (name != L"—")
	{
		for (auto& ch : name)
			if (wcschr (L"\\/:*?\"<>|", ch))
				ch = L'_';
		wcsncpy_s (file, name.c_str (), _TRUNCATE);
	}
	OPENFILENAMEW ofn = {};
	ofn.lStructSize = sizeof (ofn);
	ofn.hwndOwner = GetAncestor (hwnd_, GA_ROOT);
	ofn.lpstrFilter = Madoi::tr (L"MadoiBendEQ プリセット (*.speq)\0*.speq\0", L"MadoiBendEQ preset (*.speq)\0*.speq\0");
	ofn.lpstrFile = file;
	ofn.nMaxFile = MAX_PATH;
	ofn.lpstrInitialDir = folder.c_str ();
	ofn.lpstrDefExt = L"speq";
	ofn.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
	if (GetSaveFileNameW (&ofn))
	{
		if (savePresetFile (file, controller_->curve ()))
			controller_->setPresetName (presetDisplayName (file));
		else
			MessageBoxW (hwnd_, Madoi::tr (L"保存できませんでした。", L"Could not save the file."), L"MadoiBendEQ",
			             MB_OK | MB_ICONWARNING);
		InvalidateRect (hwnd_, nullptr, FALSE);
	}
}

// ファイルを選んで読み込む(プリセットのフォルダ以外に置いたものも読める)
void EditorView::loadPresetDialog ()
{
	if (!controller_)
		return;
	const std::wstring folder = presetFolder ();
	wchar_t file[MAX_PATH] = L"";
	OPENFILENAMEW ofn = {};
	ofn.lStructSize = sizeof (ofn);
	ofn.hwndOwner = GetAncestor (hwnd_, GA_ROOT);
	ofn.lpstrFilter = Madoi::tr (L"MadoiBendEQ プリセット (*.speq)\0*.speq\0", L"MadoiBendEQ preset (*.speq)\0*.speq\0");
	ofn.lpstrFile = file;
	ofn.nMaxFile = MAX_PATH;
	ofn.lpstrInitialDir = folder.c_str ();
	ofn.lpstrDefExt = L"speq";
	ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
	if (!GetOpenFileNameW (&ofn))
		return;
	Curve c;
	if (loadPresetFile (file, c))
	{
		controller_->pushUndo ();
		controller_->setCurve (c);
		controller_->setPresetName (presetDisplayName (file));
	}
	else
	{
		MessageBoxW (hwnd_, Madoi::tr (L"プリセットとして読めませんでした。", L"Could not read the file as a preset."),
		             L"MadoiBendEQ", MB_OK | MB_ICONWARNING);
	}
	InvalidateRect (hwnd_, nullptr, FALSE);
}

//------------------------------------------------------------------------------
// プリセット
//------------------------------------------------------------------------------
D2D1_RECT_F EditorView::presetRect (const Layout& l) const
{
	// グラフの上の余白(高さ 32)の左端。画面が狭いときは縮める
	const float w = std::min (260.0f, std::max (120.0f, l.plotW () * 0.4f));
	return D2D1::RectF (l.left, 5.0f, l.left + w, 27.0f);
}

void EditorView::appendPresetItems (HMENU menu, const std::vector<std::wstring>& userFiles, bool withFlat)
{
	if (withFlat)
		AppendMenuW (menu, MF_STRING, kPresetFlat, Controller::flatName ());
	const auto& builtins = builtinPresets ();
	for (size_t i = 0; i < builtins.size (); ++i)
		AppendMenuW (menu, MF_STRING, kPresetBuiltinBase + static_cast<UINT> (i), builtins[i].name.c_str ());
	AppendMenuW (menu, MF_SEPARATOR, 0, nullptr);
	if (userFiles.empty ())
		AppendMenuW (menu, MF_STRING | MF_GRAYED, 0, Madoi::tr (L"(保存したプリセットはありません)", L"(No saved presets)"));
	for (size_t i = 0; i < userFiles.size () && i < static_cast<size_t> (kPresetUserMax); ++i)
		AppendMenuW (menu, MF_STRING, kPresetUserBase + static_cast<UINT> (i), presetDisplayName (userFiles[i]).c_str ());
	AppendMenuW (menu, MF_SEPARATOR, 0, nullptr);
	AppendMenuW (menu, MF_STRING, kPresetSave, Madoi::tr (L"今のカーブを保存...", L"Save current curve..."));
	AppendMenuW (menu, MF_STRING, kPresetLoad, Madoi::tr (L"ファイルから読み込む...", L"Load from file..."));
	AppendMenuW (menu, MF_STRING, kPresetOpenFolder, Madoi::tr (L"プリセットのフォルダを開く", L"Open preset folder"));
}

bool EditorView::handlePresetCommand (int cmd, const std::vector<std::wstring>& userFiles)
{
	if (!controller_)
		return false;
	const auto& builtins = builtinPresets ();
	if (cmd >= kPresetUserBase && cmd < kPresetUserBase + kPresetUserMax)
	{
		const size_t i = static_cast<size_t> (cmd - kPresetUserBase);
		Curve c;
		if (i < userFiles.size () && loadPresetFile (userFiles[i], c))
		{
			controller_->pushUndo ();
			controller_->setCurve (c);
			controller_->setPresetName (presetDisplayName (userFiles[i]));
		}
		else
		{
			MessageBeep (MB_ICONWARNING);
		}
		return true;
	}
	if (cmd >= kPresetBuiltinBase && cmd < kPresetUserBase)
	{
		const size_t i = static_cast<size_t> (cmd - kPresetBuiltinBase);
		if (i < builtins.size ())
		{
			controller_->pushUndo ();
			controller_->setCurve (builtins[i].curve);
			controller_->setPresetName (builtins[i].name, static_cast<int> (i));
		}
		return true;
	}
	switch (cmd)
	{
		case kPresetFlat:
			controller_->pushUndo ();
			controller_->setCurve (Curve ());
			controller_->setPresetName (Controller::flatName (), PresetLabel::kDefault);
			return true;
		case kPresetSave: savePresetDialog (); return true;
		case kPresetLoad: loadPresetDialog (); return true;
		case kPresetOpenFolder:
			ShellExecuteW (nullptr, L"open", presetFolder ().c_str (), nullptr, nullptr, SW_SHOWNORMAL);
			return true;
		default: return false;
	}
}

// 左上のボタンから開くプリセットの一覧(他のプラグインと同じ形)
void EditorView::showPresetMenu ()
{
	if (!controller_)
		return;
	HMENU menu = CreatePopupMenu ();
	if (!menu)
		return;
	const std::vector<std::wstring> userFiles = listUserPresets ();
	appendPresetItems (menu, userFiles, true);

	const Layout l = computeLayout ();
	const D2D1_RECT_F r = presetRect (l);
	const float s = dpiScale ();
	POINT pt {static_cast<LONG> (r.left * s), static_cast<LONG> (r.bottom * s)};
	ClientToScreen (hwnd_, &pt);
	const int cmd = TrackPopupMenu (menu, TPM_RETURNCMD | TPM_LEFTALIGN | TPM_TOPALIGN | TPM_NONOTIFY, pt.x, pt.y, 0,
	                                hwnd_, nullptr);
	DestroyMenu (menu);
	handlePresetCommand (cmd, userFiles);
	hoverIndex_ = -1;
	InvalidateRect (hwnd_, nullptr, FALSE);
}

//------------------------------------------------------------------------------
// 数値入力(小さなポップアップウィンドウ。モーダルにはしない)
//------------------------------------------------------------------------------
void EditorView::openPointEditor (int index)
{
	closePointEditor (false);
	if (!controller_ || !hwnd_ || index < 0 || index >= handleCount ())
		return;
	const Layout l = computeLayout ();
	const Curve& cur = controller_->curve ();
	double hz = 0.0, db = 0.0;
	handleValue (index, hz, db);
	popupBand_ = handleIsBand (index) ? handleBand (index) : -1;
	popupOrigHz_ = popupBand_ >= 0 ? cur.band (popupBand_).hz : cur.point (index).hz;
	popupEndpoint_ = popupBand_ < 0 && cur.isEndpoint (index);
	const Band band = popupBand_ >= 0 ? cur.band (popupBand_) : Band ();
	if (popupBand_ >= 0)
		db = band.db; // バンドはゲインそのものを入力する(シェルフでも半分にしない)

	const float s = dpiScale ();
	auto px = [s] (float v) { return static_cast<int> (v * s + 0.5f); };
	const int w = px (320.0f), h = px (100.0f);

	// ハンドルの右下に出す(画面からはみ出さないように)
	const D2D1_POINT_2F hp = handlePos (l, index);
	POINT pt = {px (hp.x + 14.0f), px (hp.y + 14.0f)};
	ClientToScreen (hwnd_, &pt);
	MONITORINFO mi = {sizeof (mi)};
	if (GetMonitorInfoW (MonitorFromPoint (pt, MONITOR_DEFAULTTONEAREST), &mi))
	{
		pt.x = std::max (mi.rcWork.left, std::min (pt.x, mi.rcWork.right - w));
		pt.y = std::max (mi.rcWork.top, std::min (pt.y, mi.rcWork.bottom - h));
	}

	HINSTANCE hinst = moduleInstance ();
	HWND owner = GetAncestor (hwnd_, GA_ROOT);
	popup_ = CreateWindowExW (WS_EX_TOOLWINDOW, popupClassName (), L"", WS_POPUP | WS_BORDER, pt.x, pt.y,
	                          w, h, owner, nullptr, hinst, this);
	if (!popup_)
		return;

	popupFont_ = CreateFontW (-px (12.0f), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
	                          OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
	                          DEFAULT_PITCH, L"Segoe UI");
	auto child = [&] (const wchar_t* cls, const wchar_t* text, DWORD style, float x, float y, float cw,
	                  float ch, int id, DWORD exStyle = 0) {
		HWND c = CreateWindowExW (exStyle, cls, text, WS_CHILD | WS_VISIBLE | style, px (x), px (y),
		                          px (cw), px (ch), popup_,
		                          reinterpret_cast<HMENU> (static_cast<INT_PTR> (id)), hinst, nullptr);
		if (c && popupFont_)
			SendMessageW (c, WM_SETFONT, reinterpret_cast<WPARAM> (popupFont_), FALSE);
		return c;
	};

	wchar_t hzText[32], dbText[32], qText[32];
	swprintf (hzText, 32, L"%.1f", hz);
	swprintf (dbText, 32, L"%.1f", db);
	if (band.isFilter ())
		swprintf (qText, 32, L"%d", band.slope);
	else
		swprintf (qText, 32, L"%.2f", band.q);
	const bool isBand = popupBand_ >= 0;
	child (L"STATIC", Madoi::tr (L"周波数 (例: 1k, A4)", L"Frequency (e.g. 1k, A4)"), 0, 8, 6, 130, 18, -1);
	child (L"STATIC", Madoi::tr (L"ゲイン (dB)", L"Gain (dB)"), 0, 144, 6, 80, 18, -1);
	child (L"STATIC", band.isFilter () ? Madoi::tr (L"傾き dB/oct", L"Slope dB/oct") : L"Q", 0, 230, 6, 84, 18, -1);
	popupHz_ = child (L"EDIT", hzText, WS_TABSTOP | ES_AUTOHSCROLL, 8, 26, 128, 24, kIdPopupHz,
	                  WS_EX_CLIENTEDGE);
	popupDb_ = child (L"EDIT", dbText, WS_TABSTOP | ES_AUTOHSCROLL, 144, 26, 78, 24, kIdPopupDb,
	                  WS_EX_CLIENTEDGE);
	popupQ_ = child (L"EDIT", isBand ? qText : L"", WS_TABSTOP | ES_AUTOHSCROLL, 230, 26, 82, 24,
	                 kIdPopupQ, WS_EX_CLIENTEDGE);
	child (L"BUTTON", L"OK", WS_TABSTOP | BS_DEFPUSHBUTTON, 150, 62, 78, 28, IDOK);
	child (L"BUTTON", Madoi::tr (L"キャンセル", L"Cancel"), WS_TABSTOP, 234, 62, 78, 28, IDCANCEL);

	// Enter / Esc / Tab を拾う(ホストのメッセージループは IsDialogMessage を呼ばないため)
	for (HWND e : {popupHz_, popupDb_, popupQ_})
		SetWindowSubclass (e, &EditorView::editSubclassProc, 1, reinterpret_cast<DWORD_PTR> (this));

	if (popupEndpoint_)
		EnableWindow (popupHz_, FALSE); // 両端の点は周波数を変えられない
	if (band.isFilter ())
		EnableWindow (popupDb_, FALSE); // HPF / LPF にゲインは無い
	if (!isBand)
		EnableWindow (popupQ_, FALSE);  // 自由な点に Q は無い

	ShowWindow (popup_, SW_SHOW);
	SetForegroundWindow (popup_);
	HWND first = popupEndpoint_ ? popupDb_ : popupHz_;
	SetFocus (first);
	SendMessageW (first, EM_SETSEL, 0, -1);
}

void EditorView::closePointEditor (bool apply)
{
	if (!popup_)
		return;

	if (apply && controller_)
	{
		wchar_t hzText[64] = {}, dbText[64] = {}, qText[64] = {};
		GetWindowTextW (popupHz_, hzText, 64);
		GetWindowTextW (popupDb_, dbText, 64);
		GetWindowTextW (popupQ_, qText, 64);
		Curve c = controller_->curve ();
		const Curve before = c;

		if (popupBand_ >= 0)
		{
			// 開いた後にカーブが変わっていたら何もしない
			if (popupBand_ >= c.bandCount () || c.band (popupBand_).hz != popupOrigHz_)
			{
				MessageBeep (MB_ICONWARNING);
			}
			else
			{
				Band b = c.band (popupBand_);
				double hz = b.hz, db = b.db, q = 0.0;
				wchar_t* end = nullptr;
				q = std::wcstod (qText, &end);
				if (!parseFrequency (hzText, hz) || (!b.isFilter () && !parseDb (dbText, db)) ||
				    end == qText)
				{
					MessageBeep (MB_ICONWARNING); // 読めない入力。閉じずに直してもらう
					return;
				}
				b.hz = hz;
				b.db = db;
				if (b.isFilter ())
					b.slope = static_cast<int> (std::lround (q));
				else
					b.q = q;
				c.setBand (popupBand_, b);
			}
		}
		else
		{
			double hz = popupOrigHz_, db = 0.0;
			if ((!popupEndpoint_ && !parseFrequency (hzText, hz)) || !parseDb (dbText, db))
			{
				MessageBeep (MB_ICONWARNING);
				return;
			}
			// 開いた後にカーブが変わっていても、元の周波数で点を探す
			int index = -1;
			for (int i = 0; i < c.size (); ++i)
				if (c.point (i).hz == popupOrigHz_)
					index = i;
			if (index >= 0)
			{
				// 入力した dB はカーブ全体の値。バンドの分を差し引いて点に入れる
				if (c.isEndpoint (index))
				{
					c.move (index, c.point (index).hz, db - c.bandSum (c.point (index).hz));
				}
				else
				{
					// 隣の点を越える周波数も入力できるように、いったん消して入れ直す
					c.remove (index);
					if (c.insert (hz, db - c.bandSum (hz)) < 0)
					{
						MessageBeep (MB_ICONWARNING); // 他の点に近すぎる
						return;
					}
				}
			}
		}
		if (c != before)
		{
			controller_->pushUndo ();
			controller_->setCurve (c);
		}
	}

	HWND p = popup_;
	popup_ = nullptr;
	for (HWND e : {popupHz_, popupDb_, popupQ_})
		if (e)
			RemoveWindowSubclass (e, &EditorView::editSubclassProc, 1);
	popupHz_ = popupDb_ = popupQ_ = nullptr;
	SetWindowLongPtrW (p, GWLP_USERDATA, 0);
	DestroyWindow (p);
	if (popupFont_)
	{
		DeleteObject (popupFont_);
		popupFont_ = nullptr;
	}
	if (hwnd_)
	{
		SetFocus (hwnd_);
		InvalidateRect (hwnd_, nullptr, FALSE);
	}
}

LRESULT EditorView::handlePopupMessage (HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
	EditorView* self = this;
	if (popup_ == hwnd)
	{
		switch (msg)
		{
			case WM_COMMAND:
				if (LOWORD (wp) == IDOK)
				{
					self->closePointEditor (true);
					return 0;
				}
				if (LOWORD (wp) == IDCANCEL)
				{
					self->closePointEditor (false);
					return 0;
				}
				break;
			case WM_ACTIVATE:
				// 外をクリックしたら取り消し(この場で壊さず、後で閉じる)
				if (LOWORD (wp) == WA_INACTIVE)
					PostMessageW (hwnd, WM_COMMAND, IDCANCEL, 0);
				break;
			case WM_CLOSE: self->closePointEditor (false); return 0;
			default: break;
		}
	}
	return DefWindowProcW (hwnd, msg, wp, lp);
}

LRESULT CALLBACK EditorView::editSubclassProc (HWND hwnd, UINT msg, WPARAM wp, LPARAM lp,
                                               UINT_PTR /*id*/, DWORD_PTR ref)
{
	auto* self = reinterpret_cast<EditorView*> (ref);
	switch (msg)
	{
		case WM_GETDLGCODE: return DLGC_WANTALLKEYS | DefSubclassProc (hwnd, msg, wp, lp);
		case WM_KEYDOWN:
			if (self && self->popup_)
			{
				if (wp == VK_RETURN)
				{
					PostMessageW (self->popup_, WM_COMMAND, IDOK, 0);
					return 0;
				}
				if (wp == VK_ESCAPE)
				{
					PostMessageW (self->popup_, WM_COMMAND, IDCANCEL, 0);
					return 0;
				}
				if (wp == VK_TAB)
				{
					// 使える欄だけを順に回る(Shift+Tab で逆順)
					HWND order[3] = {self->popupHz_, self->popupDb_, self->popupQ_};
					int cur = 0;
					for (int i = 0; i < 3; ++i)
						if (order[i] == hwnd)
							cur = i;
					const int dir = GetKeyState (VK_SHIFT) < 0 ? 2 : 1;
					for (int k = 1; k <= 3; ++k)
					{
						HWND next = order[(cur + dir * k) % 3];
						if (IsWindowEnabled (next))
						{
							SetFocus (next);
							SendMessageW (next, EM_SETSEL, 0, -1);
							break;
						}
					}
					return 0;
				}
			}
			break;
		case WM_CHAR:
			if (wp == VK_RETURN || wp == VK_ESCAPE || wp == VK_TAB)
				return 0; // ビープ音を出さない
			break;
		default: break;
	}
	return DefSubclassProc (hwnd, msg, wp, lp);
}

//------------------------------------------------------------------------------
// A/B
//------------------------------------------------------------------------------
D2D1_RECT_F EditorView::abRect (const Layout& l, int which) const
{
	const float y0 = 6.0f, y1 = 24.0f;
	const float x = l.panelLeft + 6.0f;
	switch (which)
	{
		case 0: return D2D1::RectF (x, y0, x + 24.0f, y1);
		case 1: return D2D1::RectF (x + 27.0f, y0, x + 51.0f, y1);
		default: return D2D1::RectF (x + 56.0f, y0, x + 88.0f, y1);
	}
}

void EditorView::drawAB (const Layout& l)
{
	const int active = controller_ ? controller_->activeSlot () : 0;
	drawButton (*this, abRect (l, 0), L"A", active == 0);
	drawButton (*this, abRect (l, 1), L"B", active == 1);
	drawButton (*this, abRect (l, 2), active == 0 ? L"A→B" : L"B→A", false);
}

//------------------------------------------------------------------------------
// 実際のフィルタ特性(設計した FIR の振幅特性を黄色の線で重ねる)
//------------------------------------------------------------------------------
void EditorView::updateResponse ()
{
	if (!controller_ || !showResponse_)
		return;
	SharedState* s = controller_->shared ();
	const double sr = s ? s->sampleRate.load () : 48000.0;
	const Curve& c = controller_->curve ();
	if (respValid_ && c == respCurve_ && sr == respSr_)
		return;
	if ((dragIndex_ >= 0 || panel_.knobDragging ()) && respAge_ < 0.1)
		return;

	if (respHz_.empty ())
	{
		const int n = 512;
		respHz_.resize (n);
		for (int i = 0; i < n; ++i)
			respHz_[i] = Curve::tToHz (static_cast<double> (i) / (n - 1));
	}
	const std::vector<float> taps = designMinimumPhase (c, sr, tapsForSampleRate (sr));
	respDb_ = magnitudeResponseDb (taps, sr, respHz_);
	respCurve_ = c;
	respSr_ = sr;
	respAge_ = 0.0;
	respValid_ = true;
}

void EditorView::drawResponse (const Layout& l)
{
	if (!showResponse_ || !respValid_ || respDb_.size () != respHz_.size ())
		return;
	std::vector<D2D1_POINT_2F> pts (respDb_.size ());
	for (size_t i = 0; i < pts.size (); ++i)
	{
		const float x = l.left + l.plotW () * static_cast<float> (i) / (pts.size () - 1);
		const float y = eqDbToY (l, std::max (-40.0f, std::min (40.0f, respDb_[i])));
		pts[i] = D2D1::Point2F (x, y);
	}
	strokePolyline (pts, Theme::Response, 1.5f);
}

} // namespace BendEQ

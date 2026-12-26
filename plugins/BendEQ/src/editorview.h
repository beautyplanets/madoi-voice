// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#pragma once

#include "curve.h"

#include "d2dview.h"
#include "spectrumplot.h"
#include "widgets.h"

#include <vector>

namespace BendEQ {

using namespace Madoi;

class Controller;

//------------------------------------------------------------------------------
// MadoiBendEQ の画面。描画の土台(D2DView)、スペクトル表示(SpectrumPlot)、
// 出力パネル(OutputPanel)は共通部品を使い、ここでは EQ カーブの編集を受け持つ。
//------------------------------------------------------------------------------
class EditorView : public D2DView
{
public:
	explicit EditorView (Controller* controller);
	~EditorView () override;

	// 基準サイズ(DIP)
	static constexpr int kDefaultWidth = 1060;
	static constexpr int kDefaultHeight = 600;
	static constexpr int kMinWidth = 700;
	static constexpr int kMinHeight = 360;

protected:
	void draw () override;
	void onFrame (double dt) override;
	void onCreateResources () override;
	void onDiscardResources () override;
	void onWindowDestroying () override;
	bool onWheelNotches (float notches, bool ctrl, bool shift) override;
	bool onKey (wchar_t ch, bool ctrl, bool shift) override;
	LRESULT handleMessage (UINT msg, WPARAM wp, LPARAM lp) override;
	LRESULT handlePopupMessage (HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) override;

private:
	struct Layout
	{
		float width = 0, height = 0;                    // DIP
		float left = 0, top = 0, right = 0, bottom = 0; // グラフ領域
		float panelLeft = 0;                            // 右端の出力パネルの左端
		float plotW () const { return right - left; }
		float plotH () const { return bottom - top; }
	};

	// 色を今のブラシで描く版(共通版は色を引数に取る)
	using D2DView::drawText;
	void drawText (const wchar_t* text, float x0, float y0, float x1, float y1, IDWriteTextFormat* format,
	               DWRITE_TEXT_ALIGNMENT align, ID2D1Brush* brush);

	Layout computeLayout () const;
	void drawEqAxis (const Layout& l);
	void drawReadout (const Layout& l);

	// A/B ボタン(出力パネルの上)。which: 0 = A、1 = B、2 = コピー
	D2D1_RECT_F abRect (const Layout& l, int which) const;
	void drawAB (const Layout& l);

	// 右クリックメニュー・数値入力・ショートカット
	void showContextMenu ();
	void savePresetDialog ();
	void loadPresetDialog ();

	// プリセット(左上のボタンと右クリックメニューで共通)
	D2D1_RECT_F presetRect (const Layout& l) const;
	void showPresetMenu ();
	void appendPresetItems (HMENU menu, const std::vector<std::wstring>& userFiles, bool withFlat);
	bool handlePresetCommand (int cmd, const std::vector<std::wstring>& userFiles); // プリセットの項目なら true
	void openPointEditor (int index);
	void closePointEditor (bool apply);
	bool handleShortcut (wchar_t ch, bool ctrl, bool shift);
	static LRESULT CALLBACK editSubclassProc (HWND hwnd, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR id,
	                                          DWORD_PTR ref);

	// 実際のフィルタ特性(設計した FIR の振幅特性)
	void updateResponse ();
	void drawResponse (const Layout& l);

	// 座標変換
	float freqToX (const Layout& l, double hz) const;
	double xToFreq (const Layout& l, float x) const;
	float specDbToY (const Layout& l, float db) const;
	float yToSpecDb (const Layout& l, float y) const;
	float yToEqDb (const Layout& l, float y) const;
	float eqDbToY (const Layout& l, double db) const;

	// カーブ編集(ハンドル番号: 0〜点数-1 が自由な点、それ以降がバンド)
	int handleCount () const;
	bool handleIsBand (int h) const;
	int handleBand (int h) const;
	void handleValue (int h, double& hz, double& db) const;
	D2D1_POINT_2F handlePos (const Layout& l, int h) const;
	int hitTestPoint (const Layout& l, float x, float y) const;
	bool nearCurve (const Layout& l, float x, float y) const;
	void beginDrag (const Layout& l, int index, float mx, float my);
	void updateDrag (const Layout& l, float mx, float my, bool fine);
	void endDrag ();
	void deletePoint (int index);
	void zeroHandle (int index);
	void changeHandleType (int index, int type); // type < 0: 自由な点、0〜4: BandType
	bool wheelOnBand (float notches, bool fine);
	static const wchar_t* bandTypeName (int type);
	void drawCurve (const Layout& l);
	void drawPoints (const Layout& l);

	Controller* controller_ = nullptr;

	// 共通部品(配置は computeLayout で毎回決める)
	mutable SpectrumPlot plot_;
	mutable OutputPanel panel_;

	float eqRange_ = 30.0f; // EQ 側の縦軸は ±eqRange_ dB(30 / 18 / 12 を切り替え)

	// カーブ編集の状態
	int dragIndex_ = -1;            // ドラッグ中のハンドル(-1 = なし)
	int hoverIndex_ = -1;           // カーソルが乗っているハンドル
	float dragVX_ = 0, dragVY_ = 0; // Shift で細かく動かすための仮想カーソル(DIP)
	float lastMX_ = 0, lastMY_ = 0;
	float grabDX_ = 0, grabDY_ = 0; // 掴んだ位置とハンドルの中心のずれ

	// ホイールでの Q 変更を「元に戻す」1 回分にまとめるため
	LARGE_INTEGER lastWheelEdit_ {};
	int wheelEditHandle_ = -1;

	// 数値入力のポップアップ
	HWND popup_ = nullptr;
	HWND popupHz_ = nullptr;
	HWND popupDb_ = nullptr;
	HWND popupQ_ = nullptr;
	int popupBand_ = -1; // 編集中のバンド番号(自由な点なら -1)
	HFONT popupFont_ = nullptr;
	double popupOrigHz_ = 0.0; // 開いた後にカーブが変わっても見つけられるように周波数で覚える
	bool popupEndpoint_ = false;

	// 実際のフィルタ特性
	bool showResponse_ = true;
	bool respValid_ = false;
	Curve respCurve_;
	double respSr_ = 0.0;
	double respAge_ = 1e9;
	std::vector<double> respHz_;
	std::vector<float> respDb_;
};

} // namespace BendEQ

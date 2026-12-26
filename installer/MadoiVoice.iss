; Copyright (c) 2026 Madoi Mihoshi
; MIT License。詳細は LICENSE 参照
; MadoiVoice のインストーラー(Inno Setup 6.7 以降)
; 普段は tools\make-installer.cmd から呼ぶ。直接コンパイルする場合は、先に Release|x64 をビルドしておく。
; プラグインを足したら、[CustomMessages] [Components] [InstallDelete] [Files] に 1 行ずつ足す。
#ifndef AppVersion
  #define AppVersion "0.1.2"
#endif
#ifndef SourceDir
  #define SourceDir "..\dist\Release"
#endif
#define AppUrl "https://github.com/beautyplanets/madoi-voice"

[Setup]
AppId={{C27D94A6-1B3E-4E58-8F42-60D5A9E7B31C}
AppName=MadoiVoice
AppVersion={#AppVersion}
AppPublisher=Madoi Mihoshi
AppCopyright=Copyright (c) 2026 Madoi Mihoshi
AppPublisherURL={#AppUrl}
AppSupportURL={#AppUrl}/issues
VersionInfoVersion={#AppVersion}
; VST3 の標準フォルダ。どのホストもここをサブフォルダまで探す
DefaultDirName={commoncf64}\VST3\MadoiVoice
DisableDirPage=yes
DisableProgramGroupPage=yes
DirExistsWarning=no
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0
PrivilegesRequired=admin
; OBS や DAW がプラグインを掴んでいるときは、閉じるように案内する
CloseApplications=yes
CloseApplicationsFilter=*.vst3,*.exe,*.dll
RestartApplications=no
OutputDir=..\build\installer
OutputBaseFilename=MadoiVoice-{#AppVersion}-setup
UninstallDisplayName=MadoiVoice
UninstallFilesDir={app}\uninstall
Compression=lzma2/max
SolidCompression=yes
WizardStyle=modern
ShowLanguageDialog=auto

[Languages]
Name: "ja"; MessagesFile: "compiler:Languages\Japanese.isl"
Name: "en"; MessagesFile: "compiler:Default.isl"

[CustomMessages]
ja.TypeFull=すべて
en.TypeFull=All plug-ins
ja.TypeCustom=選んで入れる
en.TypeCustom=Custom
ja.MadoiBendEQ=MadoiBendEQ - カーブ EQ
en.MadoiBendEQ=MadoiBendEQ - Curve EQ
ja.MadoiDeEsser=MadoiDeEsser - 歯擦音(サ行)の抑制
en.MadoiDeEsser=MadoiDeEsser - De-esser
ja.MadoiReverb=MadoiReverb - リバーブ
en.MadoiReverb=MadoiReverb - Reverb
ja.MadoiComp=MadoiComp - コンプレッサー
en.MadoiComp=MadoiComp - Compressor
ja.MadoiMultiComp=MadoiMultiComp - マルチバンドコンプ
en.MadoiMultiComp=MadoiMultiComp - Multiband compressor
ja.MadoiMaximizer=MadoiMaximizer - マキシマイザー
en.MadoiMaximizer=MadoiMaximizer - Maximizer
ja.MadoiGate=MadoiGate - ゲート / ダッキング
en.MadoiGate=MadoiGate - Gate / ducking
ja.MadoiRetro=MadoiRetro - レトロゲーム音の補正
en.MadoiRetro=MadoiRetro - Retro game audio enhancer
ja.MadoiLoudness=MadoiLoudness - ラウドネスメーター
en.MadoiLoudness=MadoiLoudness - Loudness meter
ja.MadoiVoiceChanger=MadoiVoiceChanger - ボイスチェンジャー
en.MadoiVoiceChanger=MadoiVoiceChanger - Voice changer
ja.MadoiLeveler=MadoiLeveler - オートレベラー
en.MadoiLeveler=MadoiLeveler - Auto leveler
ja.MadoiDoubler=MadoiDoubler - ダブラー
en.MadoiDoubler=MadoiDoubler - Doubler
ja.MadoiTune=MadoiTune - ピッチ補正
en.MadoiTune=MadoiTune - Pitch correction
ja.MadoiShift=MadoiShift - ピッチシフター
en.MadoiShift=MadoiShift - Pitch shifter
ja.MadoiDenoise=MadoiDenoise - ノイズ抑制
en.MadoiDenoise=MadoiDenoise - Noise suppression
ja.MadoiDelay=MadoiDelay - ディレイ
en.MadoiDelay=MadoiDelay - Delay
ja.MadoiExciter=MadoiExciter - エキサイター
en.MadoiExciter=MadoiExciter - Exciter
ja.MadoiBreath=MadoiBreath - ブレスの抑制
en.MadoiBreath=MadoiBreath - Breath reduction
ja.MadoiPitchMonitor=MadoiPitchMonitor - 音高モニター
en.MadoiPitchMonitor=MadoiPitchMonitor - Pitch monitor
ja.MadoiHarmony=MadoiHarmony - ハーモナイザー
en.MadoiHarmony=MadoiHarmony - Harmonizer
ja.MadoiChorus=MadoiChorus - コーラス / フランジャー
en.MadoiChorus=MadoiChorus - Chorus / flanger
ja.MadoiDePlosive=MadoiDePlosive - 破裂音の抑制
en.MadoiDePlosive=MadoiDePlosive - Plosive reduction
ja.MadoiMouthClick=MadoiMouthClick - 口のクリック音の抑制
en.MadoiMouthClick=MadoiMouthClick - Mouth click reduction
ja.MadoiResonance=MadoiResonance - 耳に刺さる帯域の抑制
en.MadoiResonance=MadoiResonance - Resonance suppression
ja.MadoiDeRev=MadoiDeRev - 部屋の響きの抑制
en.MadoiDeRev=MadoiDeRev - Room reverb reduction
ja.MadoiAutoAdapt=MadoiAutoAdapt - 曲のキーの判定
en.MadoiAutoAdapt=MadoiAutoAdapt - Key detection
ja.MadoiSaturator=MadoiSaturator - サチュレーター
en.MadoiSaturator=MadoiSaturator - Saturator

[Types]
Name: "full"; Description: "{cm:TypeFull}"
Name: "custom"; Description: "{cm:TypeCustom}"; Flags: iscustom

[Components]
Name: "MadoiBendEQ"; Description: "{cm:MadoiBendEQ}"; Types: full
Name: "MadoiDeEsser"; Description: "{cm:MadoiDeEsser}"; Types: full
Name: "MadoiReverb"; Description: "{cm:MadoiReverb}"; Types: full
Name: "MadoiComp"; Description: "{cm:MadoiComp}"; Types: full
Name: "MadoiMultiComp"; Description: "{cm:MadoiMultiComp}"; Types: full
Name: "MadoiMaximizer"; Description: "{cm:MadoiMaximizer}"; Types: full
Name: "MadoiGate"; Description: "{cm:MadoiGate}"; Types: full
Name: "MadoiRetro"; Description: "{cm:MadoiRetro}"; Types: full
Name: "MadoiLoudness"; Description: "{cm:MadoiLoudness}"; Types: full
Name: "MadoiVoiceChanger"; Description: "{cm:MadoiVoiceChanger}"; Types: full
Name: "MadoiLeveler"; Description: "{cm:MadoiLeveler}"; Types: full
Name: "MadoiDoubler"; Description: "{cm:MadoiDoubler}"; Types: full
Name: "MadoiTune"; Description: "{cm:MadoiTune}"; Types: full
Name: "MadoiShift"; Description: "{cm:MadoiShift}"; Types: full
Name: "MadoiDenoise"; Description: "{cm:MadoiDenoise}"; Types: full
Name: "MadoiDelay"; Description: "{cm:MadoiDelay}"; Types: full
Name: "MadoiExciter"; Description: "{cm:MadoiExciter}"; Types: full
Name: "MadoiBreath"; Description: "{cm:MadoiBreath}"; Types: full
Name: "MadoiPitchMonitor"; Description: "{cm:MadoiPitchMonitor}"; Types: full
Name: "MadoiHarmony"; Description: "{cm:MadoiHarmony}"; Types: full
Name: "MadoiChorus"; Description: "{cm:MadoiChorus}"; Types: full
Name: "MadoiDePlosive"; Description: "{cm:MadoiDePlosive}"; Types: full
Name: "MadoiMouthClick"; Description: "{cm:MadoiMouthClick}"; Types: full
Name: "MadoiResonance"; Description: "{cm:MadoiResonance}"; Types: full
Name: "MadoiDeRev"; Description: "{cm:MadoiDeRev}"; Types: full
Name: "MadoiAutoAdapt"; Description: "{cm:MadoiAutoAdapt}"; Types: full
Name: "MadoiSaturator"; Description: "{cm:MadoiSaturator}"; Types: full

; 入れ直すときに、選ばなかったプラグインを消す
[InstallDelete]
; 改名したプラグインの旧版(両方あるとクラス ID が重なる)
Type: filesandordirs; Name: "{app}\SplineEQ.vst3"
Type: filesandordirs; Name: "{app}\MadoiAutoKey.vst3"
Type: filesandordirs; Name: "{app}\MadoiDeRoom.vst3"
Type: filesandordirs; Name: "{app}\MadoiBendEQ.vst3"
Type: filesandordirs; Name: "{app}\MadoiDeEsser.vst3"
Type: filesandordirs; Name: "{app}\MadoiReverb.vst3"
Type: filesandordirs; Name: "{app}\MadoiComp.vst3"
Type: filesandordirs; Name: "{app}\MadoiMultiComp.vst3"
Type: filesandordirs; Name: "{app}\MadoiMaximizer.vst3"
Type: filesandordirs; Name: "{app}\MadoiGate.vst3"
Type: filesandordirs; Name: "{app}\MadoiRetro.vst3"
Type: filesandordirs; Name: "{app}\MadoiLoudness.vst3"
Type: filesandordirs; Name: "{app}\MadoiVoiceChanger.vst3"
Type: filesandordirs; Name: "{app}\MadoiLeveler.vst3"
Type: filesandordirs; Name: "{app}\MadoiDoubler.vst3"
Type: filesandordirs; Name: "{app}\MadoiTune.vst3"
Type: filesandordirs; Name: "{app}\MadoiShift.vst3"
Type: filesandordirs; Name: "{app}\MadoiDenoise.vst3"
Type: filesandordirs; Name: "{app}\MadoiDelay.vst3"
Type: filesandordirs; Name: "{app}\MadoiExciter.vst3"
Type: filesandordirs; Name: "{app}\MadoiBreath.vst3"
Type: filesandordirs; Name: "{app}\MadoiPitchMonitor.vst3"
Type: filesandordirs; Name: "{app}\MadoiHarmony.vst3"
Type: filesandordirs; Name: "{app}\MadoiChorus.vst3"
Type: filesandordirs; Name: "{app}\MadoiDePlosive.vst3"
Type: filesandordirs; Name: "{app}\MadoiMouthClick.vst3"
Type: filesandordirs; Name: "{app}\MadoiResonance.vst3"
Type: filesandordirs; Name: "{app}\MadoiDeRev.vst3"
Type: filesandordirs; Name: "{app}\MadoiAutoAdapt.vst3"
Type: filesandordirs; Name: "{app}\MadoiSaturator.vst3"

; フォルダが前からあった場合も、空になったらアンインストールで消す
[Dirs]
Name: "{app}"; Flags: uninsalwaysuninstall

[Files]
Source: "{#SourceDir}\MadoiBendEQ.vst3\*"; DestDir: "{app}\MadoiBendEQ.vst3"; Components: MadoiBendEQ; Flags: ignoreversion recursesubdirs
Source: "{#SourceDir}\MadoiDeEsser.vst3\*"; DestDir: "{app}\MadoiDeEsser.vst3"; Components: MadoiDeEsser; Flags: ignoreversion recursesubdirs
Source: "{#SourceDir}\MadoiReverb.vst3\*"; DestDir: "{app}\MadoiReverb.vst3"; Components: MadoiReverb; Flags: ignoreversion recursesubdirs
Source: "{#SourceDir}\MadoiComp.vst3\*"; DestDir: "{app}\MadoiComp.vst3"; Components: MadoiComp; Flags: ignoreversion recursesubdirs
Source: "{#SourceDir}\MadoiMultiComp.vst3\*"; DestDir: "{app}\MadoiMultiComp.vst3"; Components: MadoiMultiComp; Flags: ignoreversion recursesubdirs
Source: "{#SourceDir}\MadoiMaximizer.vst3\*"; DestDir: "{app}\MadoiMaximizer.vst3"; Components: MadoiMaximizer; Flags: ignoreversion recursesubdirs
Source: "{#SourceDir}\MadoiGate.vst3\*"; DestDir: "{app}\MadoiGate.vst3"; Components: MadoiGate; Flags: ignoreversion recursesubdirs
Source: "{#SourceDir}\MadoiRetro.vst3\*"; DestDir: "{app}\MadoiRetro.vst3"; Components: MadoiRetro; Flags: ignoreversion recursesubdirs
Source: "{#SourceDir}\MadoiLoudness.vst3\*"; DestDir: "{app}\MadoiLoudness.vst3"; Components: MadoiLoudness; Flags: ignoreversion recursesubdirs
Source: "{#SourceDir}\MadoiVoiceChanger.vst3\*"; DestDir: "{app}\MadoiVoiceChanger.vst3"; Components: MadoiVoiceChanger; Flags: ignoreversion recursesubdirs
Source: "{#SourceDir}\MadoiLeveler.vst3\*"; DestDir: "{app}\MadoiLeveler.vst3"; Components: MadoiLeveler; Flags: ignoreversion recursesubdirs
Source: "{#SourceDir}\MadoiDoubler.vst3\*"; DestDir: "{app}\MadoiDoubler.vst3"; Components: MadoiDoubler; Flags: ignoreversion recursesubdirs
Source: "{#SourceDir}\MadoiTune.vst3\*"; DestDir: "{app}\MadoiTune.vst3"; Components: MadoiTune; Flags: ignoreversion recursesubdirs
Source: "{#SourceDir}\MadoiShift.vst3\*"; DestDir: "{app}\MadoiShift.vst3"; Components: MadoiShift; Flags: ignoreversion recursesubdirs
Source: "{#SourceDir}\MadoiDenoise.vst3\*"; DestDir: "{app}\MadoiDenoise.vst3"; Components: MadoiDenoise; Flags: ignoreversion recursesubdirs
Source: "{#SourceDir}\MadoiDelay.vst3\*"; DestDir: "{app}\MadoiDelay.vst3"; Components: MadoiDelay; Flags: ignoreversion recursesubdirs
Source: "{#SourceDir}\MadoiExciter.vst3\*"; DestDir: "{app}\MadoiExciter.vst3"; Components: MadoiExciter; Flags: ignoreversion recursesubdirs
Source: "{#SourceDir}\MadoiBreath.vst3\*"; DestDir: "{app}\MadoiBreath.vst3"; Components: MadoiBreath; Flags: ignoreversion recursesubdirs
Source: "{#SourceDir}\MadoiPitchMonitor.vst3\*"; DestDir: "{app}\MadoiPitchMonitor.vst3"; Components: MadoiPitchMonitor; Flags: ignoreversion recursesubdirs
Source: "{#SourceDir}\MadoiHarmony.vst3\*"; DestDir: "{app}\MadoiHarmony.vst3"; Components: MadoiHarmony; Flags: ignoreversion recursesubdirs
Source: "{#SourceDir}\MadoiChorus.vst3\*"; DestDir: "{app}\MadoiChorus.vst3"; Components: MadoiChorus; Flags: ignoreversion recursesubdirs
Source: "{#SourceDir}\MadoiDePlosive.vst3\*"; DestDir: "{app}\MadoiDePlosive.vst3"; Components: MadoiDePlosive; Flags: ignoreversion recursesubdirs
Source: "{#SourceDir}\MadoiMouthClick.vst3\*"; DestDir: "{app}\MadoiMouthClick.vst3"; Components: MadoiMouthClick; Flags: ignoreversion recursesubdirs
Source: "{#SourceDir}\MadoiResonance.vst3\*"; DestDir: "{app}\MadoiResonance.vst3"; Components: MadoiResonance; Flags: ignoreversion recursesubdirs
Source: "{#SourceDir}\MadoiDeRev.vst3\*"; DestDir: "{app}\MadoiDeRev.vst3"; Components: MadoiDeRev; Flags: ignoreversion recursesubdirs
Source: "{#SourceDir}\MadoiAutoAdapt.vst3\*"; DestDir: "{app}\MadoiAutoAdapt.vst3"; Components: MadoiAutoAdapt; Flags: ignoreversion recursesubdirs
Source: "{#SourceDir}\MadoiSaturator.vst3\*"; DestDir: "{app}\MadoiSaturator.vst3"; Components: MadoiSaturator; Flags: ignoreversion recursesubdirs
Source: "..\LICENSE"; DestDir: "{app}"; DestName: "LICENSE.txt"; Flags: ignoreversion
Source: "..\THIRD_PARTY_NOTICES.txt"; DestDir: "{app}"; Flags: ignoreversion

[Code]
{ 旧名のプラグインを掴んでいるホストも、閉じる案内の対象にする }
procedure RegisterExtraCloseApplicationsResources;
begin
  RegisterExtraCloseApplicationsResource(False, ExpandConstant('{app}\SplineEQ.vst3\Contents\x86_64-win\SplineEQ.vst3'));
  RegisterExtraCloseApplicationsResource(False, ExpandConstant('{app}\MadoiAutoKey.vst3\Contents\x86_64-win\MadoiAutoKey.vst3'));
  RegisterExtraCloseApplicationsResource(False, ExpandConstant('{app}\MadoiDeRoom.vst3\Contents\x86_64-win\MadoiDeRoom.vst3'));
end;

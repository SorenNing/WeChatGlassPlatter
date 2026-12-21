#!/usr/bin/env python3
from pathlib import Path
import re, ast, plistlib, hashlib
base = Path(__file__).resolve().parents[1]
def read(p): return (base / p).read_text()
main = read('Sources/WeChatGlassPlatter.m')
objc = main.replace('#include "Platter.inc"', read('Sources/Platter.inc'))
swift = read('Sources/WGPGlass.swift')
assert plistlib.loads((base/'WeChatGlassPlatter.plist').read_bytes()) == {'Filter':{'Bundles':['com.tencent.xin']}}
assert 'com.tencent.xin' in main and '@"8.0.81"' in main and 'dispatch_once(&once' in main
classes = re.findall(r'@"(\w+)"',main.split('dispatch_once(&once')[1])
assert len(classes) == len(set(classes)) and len(classes) == 22
assert not any(re.search('TabBar|TabItem|Pay|Keyboard|Secure',c,re.I) or c in ['UIView','UIButton','UIControl','MMUIButton','MMPageSheetProviderView','MMUINavigationBar','WCCustomNavigationBar','MMPageSheetNavigationBar','WCCanvasActionSheet','MJActionPanelMainMenuView'] for c in classes)
assert 'UITabBar.class' in main and 'secureTextEntry' in main
for name in ('MMBarButton','MMMenuContentView','MMScrollActionSheet','MMUISearchBar','WCSearchBar','MMInputToolView','CommonMessageCellView','TextMessageCellView','VoiceMessageCellView','MMHookUIAlertView'): assert name in classes
assert all(x not in objc for x in ('dispatch_after','dispatch_async','CADisplayLink','NSTimer','method_exchangeImplementations','[host removeFromSuperview]','[owner removeFromSuperview]','[v removeFromSuperview]','layoutIfNeeded','.background = nil','UITextBorderStyleNone','barTintColor ='))
for token in ('[node isKindOfClass:WGPPlatter.class]', 'if (role != WGPBar || slot == WGPOwned)', 'p.superview != parent', 'b.platter = p =', 'p.body.effect', 'performWithoutAnimation:', 'WGPDirect', 'WGPArray', 'WGPConfig', 'claim.binding != b', 'WGPValidSurface', 'WGPBarItemEligible', 'WGPPlainBase', 'WGPButtonFrame', 'WGPExpandGlass', 'WGPAvoidOverlap', 'WGPInsideMenu', 'WGPAdaptMenuNode', 'WGPDisableNative', 'WGPRestoreNative', 'WGPRestoreBackgrounds', 'WGPEditorForTool', 'WGPSearchRoot', 'WGPSearchBoxForField', 'WGPWatchVisibility', 'WGPClearSearchBgTree', 'UISearchTextField', 'setDictationIconMaskColor:', 'm_viewBg', 'MainFrameActionFloatView', 'WCOperateFloatView', 'didMoveToSuperview','setNeedsLayout','didMoveToWindow'):
    assert token in objc, token
assert objc.count('[[WGPPlatter alloc]')==1 and objc.count('[[UIVisualEffectView alloc]')==1
assert 'UIVisualEffectView(' not in swift and '@objc(WGPGlass)' in swift
for token in ('materialForView:', 'drawOn:rect:radius:', 'detach', 'systemUltraThinMaterialLight','systemUltraThinMaterialDark', 'edgeImages(', 'shadowImage(', 'ngRimCoverage('): assert token in swift
assert hashlib.sha256((base/'Vendor/GlassPlatter/GlassPlatterView.swift').read_bytes()).hexdigest() == '9a0daa5bb42a79b21cfab489edbe44d7e22297fc9646f073b844d5a54ae984d9'
assert read('LICENSE') == read('Vendor/GlassPlatter/LICENSE') and read('Vendor/GlassPlatter/NOTICE').strip() in read('NOTICE')
assert 'Author: Ning\n' in read('control') and 'Maintainer: Ning\n' in read('control')
assert '底部 Tab' in read('README.md')
for path in (base/'tools').glob('*.py'): ast.parse(path.read_text())
code=re.sub(r'//[^\n]*|/\*.*?\*/','',objc,flags=re.S)
functions = list(re.finditer(r'(?m)^static [^;{}\n]+?\b(WGP\w+)\s*\(',code))
for f in functions:
    first = re.search(r'\b'+f[1]+r'\s*\(',code)
    assert first.start()==f.start(1) or re.search(r'\b'+f[1]+r'\([^;{}]*\);',code[:f.start()]),f[1]
assert len(functions)>15
print(f'Source checks OK: {len(classes)} named targets; {len(functions)} static functions; one fallback creation site.')

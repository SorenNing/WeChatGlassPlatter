#import "WeChatGlassPlatter.h"
#import <objc/runtime.h>
#import <objc/message.h>
#import <math.h>

// The version-specific array path is used only if there is one blur and no
// public effect. Never erase vibrancy, foreground effects or multiple filters.
@interface UIVisualEffectView (WGPBackground)
@property(nonatomic,copy) NSArray<UIVisualEffect *> *backgroundEffects;
@end

typedef NS_ENUM(NSUInteger, WGPRole) {
    WGPBar, WGPButton, WGPSearch, WGPChat, WGPComment, WGPBubble, WGPReply, WGPAnchored,
    WGPMenu, WGPScrollSheet, WGPPageSheet, WGPPanel
};
typedef NS_ENUM(NSUInteger, WGPSlot) { WGPDirect, WGPArray, WGPConfig, WGPOwned };

// One persistent, non-interactive surface per target. The rim stays outside
// the clipped body. Its owner, never the window, controls lifetime.
@interface WGPPlatter : UIView
@property(nonatomic,strong) UIVisualEffectView *body;
@property(nonatomic,strong) CALayer *rimLayer;
@property(nonatomic,weak) UIView *owner;
@property(nonatomic) UIUserInterfaceStyle style;
- (UIVisualEffectView *)ensureBody;
@end
@implementation WGPPlatter
- (instancetype)initWithFrame:(CGRect)frame {
    if ((self = [super initWithFrame:frame])) {
        self.userInteractionEnabled = NO;
        self.accessibilityElementsHidden = YES;
        self.opaque = NO;
    }
    return self;
}
- (UIVisualEffectView *)ensureBody {
    if (!_body) {
        _body = [[UIVisualEffectView alloc] initWithEffect:nil];
        _body.clipsToBounds = YES;
        _body.userInteractionEnabled = NO;
        _body.frame = self.bounds;
        _body.autoresizingMask = UIViewAutoresizingFlexibleWidth | UIViewAutoresizingFlexibleHeight;
        [self insertSubview:_body atIndex:0];
    }
    return _body;
}
- (void)didMoveToSuperview {
    [super didMoveToSuperview];
    if (!self.superview && self.owner.window) [self.owner setNeedsLayout];
}
- (void)traitCollectionDidChange:(UITraitCollection *)old {
    [super traitCollectionDidChange:old];
    if ([self.traitCollection hasDifferentColorAppearanceComparedToTraitCollection:old])
        [self.owner setNeedsLayout];
}
@end
static char kBinding, kClaim, kBusy, kShift, kSkinObs;

@interface WGPBinding : NSObject
@property(nonatomic,weak) UIView *host;
@property(nonatomic,weak) UIView *nativeHost;
@property(nonatomic) WGPSlot slot;
@property(nonatomic,strong) UIBlurEffect *original;
@property(nonatomic,strong) UIBlurEffect *applied;
@property(nonatomic,strong) WGPGlass *glass;
@property(nonatomic,strong) WGPPlatter *platter;
@property(nonatomic,strong) NSMapTable<UIView *, UIColor *> *fills;
@property(nonatomic,strong) NSMapTable<UIView *, NSNumber *> *borders;
@property(nonatomic,strong) NSMapTable<UIImageView *, UIImage *> *images;
@property(nonatomic,strong) NSMapTable<UIView *, NSNumber *> *faded;
@property(nonatomic,strong) NSMapTable<UILabel *, UIColor *> *labelColors;
@property(nonatomic,strong) NSMapTable<UIButton *, UIColor *> *btnTitleColors;
@property(nonatomic,strong) NSMapTable<UIView *, UIColor *> *tintColors;
@property(nonatomic,strong) NSMutableArray<UIView *> *lockedSkins;
@property(nonatomic,strong) NSMutableArray<UIImageView *> *lockedImages;
@property(nonatomic,strong) NSMutableArray<UIView *> *lockedAlphas;
@property(nonatomic) BOOL lockingSkin;
@property(nonatomic,strong) UIBackgroundConfiguration *savedButtonBackground;
@property(nonatomic,strong) NSMutableDictionary<NSNumber *, UIImage *> *savedButtonBgImages;
@property(nonatomic) BOOL clearedConfigBackground;
@property(nonatomic) BOOL nativeCleared;
@property(nonatomic) UIUserInterfaceStyle style;
- (void)lockSkinView:(UIView *)view;
- (void)lockImageView:(UIImageView *)imageView;
- (void)lockHiddenAlphaView:(UIView *)view;
- (void)unlockSkins;
@end
@implementation WGPBinding
- (void)lockSkinView:(UIView *)view {
    if (!view || [view isKindOfClass:UIVisualEffectView.class] || [view isKindOfClass:WGPPlatter.class]) return;
    if (!_lockedSkins) _lockedSkins = [NSMutableArray new];
    if ([_lockedSkins containsObject:view]) return;
    [_lockedSkins addObject:view];
    [view addObserver:self forKeyPath:@"backgroundColor" options:NSKeyValueObservingOptionNew context:&kSkinObs];
    [view addObserver:self forKeyPath:@"clipsToBounds" options:NSKeyValueObservingOptionNew context:&kSkinObs];
    [view.layer addObserver:self forKeyPath:@"backgroundColor" options:NSKeyValueObservingOptionNew context:&kSkinObs];
}
- (void)lockImageView:(UIImageView *)imageView {
    if (!imageView || ![imageView isKindOfClass:UIImageView.class]) return;
    if (!_lockedImages) _lockedImages = [NSMutableArray new];
    if ([_lockedImages containsObject:imageView]) return;
    [_lockedImages addObject:imageView];
    [imageView addObserver:self forKeyPath:@"image" options:NSKeyValueObservingOptionNew context:&kSkinObs];
}
- (void)lockHiddenAlphaView:(UIView *)view {
    if (!view || [view isKindOfClass:WGPPlatter.class]) return;
    if (!_lockedAlphas) _lockedAlphas = [NSMutableArray new];
    if ([_lockedAlphas containsObject:view]) return;
    [_lockedAlphas addObject:view];
    [view addObserver:self forKeyPath:@"alpha" options:NSKeyValueObservingOptionNew context:&kSkinObs];
    [view.layer addObserver:self forKeyPath:@"opacity" options:NSKeyValueObservingOptionNew context:&kSkinObs];
}
- (void)unlockSkins {
    if (_lockedSkins.count) {
        NSArray<UIView *> *items = [_lockedSkins copy];
        [_lockedSkins removeAllObjects];
        for (UIView *view in items) {
            @try {
                [view removeObserver:self forKeyPath:@"backgroundColor" context:&kSkinObs];
                [view removeObserver:self forKeyPath:@"clipsToBounds" context:&kSkinObs];
                [view.layer removeObserver:self forKeyPath:@"backgroundColor" context:&kSkinObs];
            } @catch (__unused NSException *e) {}
        }
    }
    if (_lockedImages.count) {
        NSArray<UIImageView *> *imgs = [_lockedImages copy];
        [_lockedImages removeAllObjects];
        for (UIImageView *iv in imgs) {
            @try {
                [iv removeObserver:self forKeyPath:@"image" context:&kSkinObs];
            } @catch (__unused NSException *e) {}
        }
    }
    if (_lockedAlphas.count) {
        NSArray<UIView *> *alphas = [_lockedAlphas copy];
        [_lockedAlphas removeAllObjects];
        for (UIView *view in alphas) {
            @try {
                [view removeObserver:self forKeyPath:@"alpha" context:&kSkinObs];
                [view.layer removeObserver:self forKeyPath:@"opacity" context:&kSkinObs];
            } @catch (__unused NSException *e) {}
        }
    }
}
- (void)observeValueForKeyPath:(NSString *)keyPath ofObject:(id)object change:(NSDictionary<NSKeyValueChangeKey,id> *)change context:(void *)context {
    if (context != &kSkinObs) {
        [super observeValueForKeyPath:keyPath ofObject:object change:change context:context];
        return;
    }
    if (_lockingSkin || !NSThread.isMainThread) return;
    _lockingSkin = YES;
    @try {
        if ([object isKindOfClass:CALayer.class]) {
            CALayer *layer = (CALayer *)object;
            if ([keyPath isEqualToString:@"backgroundColor"] && layer.backgroundColor &&
                CGColorGetAlpha(layer.backgroundColor) > 0.001) {
                [CATransaction begin]; [CATransaction setDisableActions:YES];
                layer.backgroundColor = UIColor.clearColor.CGColor;
                [CATransaction commit];
            } else if ([keyPath isEqualToString:@"opacity"] && layer.opacity > 0.001f) {
                [CATransaction begin]; [CATransaction setDisableActions:YES];
                layer.opacity = 0.0f;
                [CATransaction commit];
            }
        } else if ([object isKindOfClass:UIView.class]) {
            UIView *v = (UIView *)object;
            if ([keyPath isEqualToString:@"backgroundColor"]) {
                UIColor *fill = v.backgroundColor;
                if (fill && CGColorGetAlpha([fill resolvedColorWithTraitCollection:v.traitCollection].CGColor) > 0.001) {
                    if (!_fills) _fills = [NSMapTable weakToStrongObjectsMapTable];
                    if (![_fills objectForKey:v]) [_fills setObject:fill forKey:v];
                    [CATransaction begin]; [CATransaction setDisableActions:YES];
                    v.backgroundColor = UIColor.clearColor;
                    v.layer.backgroundColor = UIColor.clearColor.CGColor;
                    [CATransaction commit];
                }
            } else if ([keyPath isEqualToString:@"alpha"] && v.alpha > 0.001) {
                if (!_faded) _faded = [NSMapTable weakToStrongObjectsMapTable];
                if (![_faded objectForKey:v]) [_faded setObject:@(v.alpha) forKey:v];
                [CATransaction begin]; [CATransaction setDisableActions:YES];
                v.alpha = 0.0;
                v.layer.opacity = 0.0f;
                [CATransaction commit];
            } else if ([keyPath isEqualToString:@"clipsToBounds"] && v.clipsToBounds) {
                v.clipsToBounds = NO;
            } else if ([keyPath isEqualToString:@"image"] && [v isKindOfClass:UIImageView.class]) {
                UIImageView *iv = (UIImageView *)v;
                if (iv.image) {
                    if (!_images) _images = [NSMapTable weakToStrongObjectsMapTable];
                    if (![_images objectForKey:iv]) [_images setObject:iv.image forKey:iv];
                    iv.image = nil;
                }
            }
        }
    } @finally {
        _lockingSkin = NO;
    }
}
- (void)dealloc {
    [self unlockSkins];
}
@end

// A carrier can also be discovered through a nested, hooked view. Do not
// make it a second owner or retain ancestors from a child view.
@interface WGPClaim : NSObject
@property(nonatomic,weak) WGPBinding *binding;
@end
@implementation WGPClaim
@end

static BOOL WGPIs(UIView *v, NSString *name) {
    Class c = objc_lookUpClass(name.UTF8String);
    return c && [v isKindOfClass:c];
}

static BOOL WGPExcluded(UIView *v) {
    if ([v isKindOfClass:UITabBar.class]) return YES;
    if ([v isKindOfClass:UITextField.class] && ((UITextField *)v).secureTextEntry) return YES;
    if ([v isKindOfClass:UITextView.class] && ((UITextView *)v).secureTextEntry) return YES;
    NSString *n = NSStringFromClass(v.class);
    return ([n rangeOfString:@"TabBar" options:NSCaseInsensitiveSearch].location != NSNotFound && ![n containsString:@"Controller"]) || [n containsString:@"TabItem"] ||
        [n containsString:@"SystemTabs"] || [n containsString:@"Keyboard"] ||
        [n containsString:@"Secure"] || [n containsString:@"Password"] ||
        [n containsString:@"Pwd"] || [n containsString:@"Pay"] || [n containsString:@"Kinda"] ||
        [n hasPrefix:@"WGP"] || [n containsString:@"GlassPlatter"];
}

static BOOL WGPAvailable(UIView *v) {
    if (!v.window) return NO;
    for (UIView *a = v; a; a = a.superview) {
        if (WGPExcluded(a)) return NO;
    }
    return YES;
}

static BOOL WGPSearchAvailable(UIView *v) {
    if (!v || !v.window) return NO;
    if ([v isKindOfClass:UITextField.class] && ((UITextField *)v).secureTextEntry) return NO;
    if ([v isKindOfClass:UITextView.class] && ((UITextView *)v).secureTextEntry) return NO;
    for (UIView *a = v; a; a = a.superview) {
        if ([a isKindOfClass:UITabBar.class]) return NO;
        NSString *n = NSStringFromClass(a.class);
        if ([n containsString:@"Keyboard"] || [n containsString:@"Secure"] ||
            [n containsString:@"Password"] || [n containsString:@"Pwd"] ||
            [n containsString:@"Pay"] || [n containsString:@"Kinda"] ||
            [n hasPrefix:@"WGP"] || [n containsString:@"GlassPlatter"]) return NO;
    }
    return YES;
}

static BOOL WGPGeometry(UIView *v) {
    CGSize s = v.bounds.size;
    return !v.hidden && s.width >= 12 && s.height >= 8 && s.width <= 4096 && s.height <= 4096;
}

// Headers supplied for WeChat 8.0.81 omit real types. Resolve only declared
// zero-argument object getters and only trust views in this exact subtree.
static UIView *WGPChild(UIView *owner, NSString *name) {
    SEL sel = sel_registerName(name.UTF8String);
    Method m = class_getInstanceMethod(owner.class, sel);
    if (!m || method_getNumberOfArguments(m) != 2) return nil;
    char type[8] = {0};
    method_getReturnType(m, type, sizeof(type));
    if (type[0] != '@') return nil;
    id child = ((id (*)(id,SEL))objc_msgSend)(owner, sel);
    if (![child isKindOfClass:UIView.class] || child == owner) return nil;
    UIView *v = child;
    return [v isDescendantOfView:owner] && WGPGeometry(v) && WGPAvailable(v) ? v : nil;
}

static BOOL WGPEqual(id a, id b) {
    return a == b || (a && b && [a isEqual:b]);
}

static UIBlurEffect *WGPRead(UIView *host, WGPSlot slot) {
    if (slot == WGPOwned) return nil;
    UIVisualEffect *e = nil;
    if (slot == WGPConfig) {
        UIBackgroundConfiguration *bg = ((UIButton *)host).configuration.background;
        if (!bg || bg.image || bg.customView) return nil;
        e = bg.visualEffect;
    } else {
        UIVisualEffectView *v = (UIVisualEffectView *)host;
        if (slot == WGPDirect) e = v.effect;
        else if (!v.effect && [v respondsToSelector:@selector(backgroundEffects)] &&
                 [v respondsToSelector:@selector(setBackgroundEffects:)]) {
            NSArray *a = v.backgroundEffects;
            if ([a isKindOfClass:NSArray.class] && a.count == 1) e = a.firstObject;
        }
    }
    return [e isKindOfClass:UIBlurEffect.class] ? (UIBlurEffect *)e : nil;
}

static void WGPWrite(UIView *host, WGPSlot slot, UIBlurEffect *effect) {
    if (slot == WGPOwned || (!effect && slot != WGPDirect)) return;
    if (slot == WGPConfig) {
        UIButton *button = (UIButton *)host;
        UIButtonConfiguration *c = [button.configuration copy];
        UIBackgroundConfiguration *bg = [c.background copy];
        if (!bg || bg.image || bg.customView) return;
        bg.visualEffect = effect;
        c.background = bg;
        button.configuration = c;
    } else if (slot == WGPArray) {
        ((UIVisualEffectView *)host).backgroundEffects = @[effect];
    } else {
        ((UIVisualEffectView *)host).effect = effect;
    }
}

static BOOL WGPFrameMatches(UIView *v, UIView *root) {
    CGRect a = [v convertRect:v.bounds toView:root], b = root.bounds;
    CGFloat w = b.size.width, h = b.size.height;
    if (CGRectIsEmpty(a) || CGRectIsEmpty(b)) return NO;
    return a.size.width >= w * 0.70 && a.size.width <= w + 12 &&
           a.size.height >= h * 0.52 && a.size.height <= h + 12 &&
           fabs(CGRectGetMidX(a) - CGRectGetMidX(b)) <= MAX(8, w * 0.12) &&
           fabs(CGRectGetMidY(a) - CGRectGetMidY(b)) <= MAX(8, h * 0.18);
}

#include "Platter.inc"

static void WGPRelease(UIView *owner, WGPBinding *b) {
    if (!b) return;
    UIView *v = b.host;
    [b unlockSkins];
    [b.glass detach];
    b.platter.owner = nil;
    [b.platter removeFromSuperview];
    WGPRestoreBackgrounds(b);
    WGPRestoreNative(b);
    WGPClaim *claim = objc_getAssociatedObject(v, &kClaim);
    if (v && claim.binding == b) {
        if (!b.nativeCleared && b.slot != WGPOwned && b.applied &&
            WGPEqual(WGPRead(v, b.slot), b.applied) && !WGPEqual(b.original, b.applied)) {
            WGPWrite(v, b.slot, b.original);
        }
        objc_setAssociatedObject(v, &kClaim, nil, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    }
    objc_setAssociatedObject(owner, &kBinding, nil, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}

// Never search the window or arbitrary descendants. Outside an explicit getter,
// allow only the background branch, not content, lists, accessory icons or masks.
static void WGPCollect(UIView *node, UIView *root, NSUInteger depth, UIView **match, BOOL *ambiguous) {
    if (!node || *ambiguous || [node isKindOfClass:WGPPlatter.class] || !WGPGeometry(node) || WGPExcluded(node)) return;
    if ([node isKindOfClass:UIVisualEffectView.class]) {
        if (WGPFrameMatches(node,root)) {
            UIVisualEffectView *effectView = (UIVisualEffectView *)node;
            if (!WGPRead(node,WGPDirect) && !WGPRead(node,WGPArray)) {
                if (effectView.effect || ([effectView respondsToSelector:@selector(backgroundEffects)] && effectView.backgroundEffects.count)) {
                    *ambiguous = YES; return;
                }
            }
            if (*match && *match != node) *ambiguous = YES;
            else *match = node;
        }
        return;
    }
    if (!depth) return;
    if (node.subviews.count > 48) { *ambiguous = YES; return; }
    for (UIView *v in node.subviews) {
        if ([v isKindOfClass:UIControl.class] || [v isKindOfClass:UIScrollView.class]) continue;
        if (![v isKindOfClass:UIVisualEffectView.class]) {
            NSString *n = NSStringFromClass(v.class);
            if (![n containsString:@"Background"] && ![n containsString:@"Backdrop"] &&
                ![n containsString:@"Material"] && ![n containsString:@"Blur"]) continue;
        }
        WGPCollect(v,root,depth-1,match,ambiguous);
        if (*ambiguous) return;
    }
}

static UIView *WGPFind(UIView *root, BOOL *ambiguous) {
    UIView *match = nil;
    WGPCollect(root,root,3,&match,ambiguous);
    return *ambiguous ? nil : match;
}

static BOOL WGPBubbleExcluded(UIView *cell) {
    NSString *n = NSStringFromClass(cell.class);
    return [n containsString:@"ImageMessage"] || [n containsString:@"VideoMessage"] ||
           [n containsString:@"Emoticon"] || [n containsString:@"Sight"] ||
           [n containsString:@"MsgMediaGroup"] || [n containsString:@"GameMessage"] ||
           [n containsString:@"FinderShare"] || [n containsString:@"ShareLive"] ||
           [n containsString:@"LocationMessage"] || [n containsString:@"RedEnvelopes"] ||
           [n containsString:@"LuckyMoney"] || [n containsString:@"Transfer"] ||
           [n containsString:@"PocketMoney"] || [n containsString:@"Gift"] ||
           [n containsString:@"Festival"] || [n containsString:@"C2C"];
}

static UIView *WGPBubbleRoot(UIView *cell) {
    if (!cell || WGPBubbleExcluded(cell)) return nil;
    WGPBinding *existing = objc_getAssociatedObject(cell, &kBinding);
    UIView *bg = WGPIvarView(cell, "m_bgImageView") ?: WGPChild(cell, @"getBgImageView");
    BOOL ownBg = (existing && existing.host == bg);
    if (!bg || bg.hidden || (!ownBg && bg.alpha < 0.05) || !WGPGeometry(bg)) {
        bg = WGPIvarView(cell, "_plainBgView") ?: WGPChild(cell, @"plainBgView");
        ownBg = (existing && existing.host == bg);
    }
    if (!bg || bg.hidden || (!ownBg && bg.alpha < 0.05) || !WGPGeometry(bg)) {
        bg = WGPIvarView(cell, "m_contentBgImageView");
        ownBg = (existing && existing.host == bg);
    }
    if (!bg || bg.hidden || (!ownBg && bg.alpha < 0.05) || !WGPGeometry(bg)) return nil;
    CGSize s = bg.bounds.size;
    if (s.width < 36 || s.height < 28) return nil;
    BOOL hasVisual = ownBg ||
                     ([bg isKindOfClass:UIImageView.class] && ((UIImageView *)bg).image != nil) ||
                     WGPHasVisibleFill(bg) || bg.layer.mask != nil || bg.layer.cornerRadius >= 4;
    if (!hasVisual) {
        UIView *plain = WGPIvarView(cell, "_plainBgView") ?: WGPChild(cell, @"plainBgView");
        if (plain && !plain.hidden && plain.alpha > 0.05 && WGPHasVisibleFill(plain)) hasVisual = YES;
    }
    return hasVisual ? bg : nil;
}

static BOOL WGPValidSurface(UIView *v, WGPRole role) {
    BOOL avail = (role == WGPSearch) ? WGPSearchAvailable(v) : WGPAvailable(v);
    if (!v || !WGPGeometry(v) || !avail || [v isKindOfClass:UIWindow.class]) return NO;
    CGSize s = v.bounds.size, win = v.window.bounds.size;
    switch (role) {
        case WGPButton: return s.height <= 124 && s.width <= win.width + 1;
        case WGPBar: return s.height <= 240;
        case WGPSearch: return s.height <= 96;
        case WGPChat: case WGPComment: return s.height <= MIN(260, win.height * 0.55);
        case WGPBubble: return s.width >= 36 && s.height >= 28 && s.width <= win.width * 0.92;
        case WGPReply: return s.width >= 24 && s.height >= 20 && s.width <= win.width * 0.92;
        case WGPPanel: case WGPMenu: case WGPAnchored:
            return s.height < win.height * 0.88 || s.width < win.width * 0.92;
        default: return YES;
    }
}

static UIView *WGPResolve(UIView *v, WGPRole role, WGPSlot *slot, UIView **nativeOut) {
    *nativeOut = nil;
    *slot = WGPOwned;
    UIView *root = nil;
    switch (role) {
        case WGPBar:
            root = WGPChild(v,@"effectSubview");
            if (!root) {
                for (UIView *child in v.subviews) {
                    if ([NSStringFromClass(child.class) isEqualToString:@"_UIBarBackground"]) {
                        root = child; break;
                    }
                }
            }
            root = root ?: v;
            break;
        case WGPButton:
            if ([v isKindOfClass:UIButton.class] && ((UIButton *)v).configuration) {
                if (((UIButton *)v).configuration.background.customView) return nil;
                if (WGPRead(v,WGPConfig)) { *slot = WGPConfig; *nativeOut = v; }
            }
            root = v;
            break;
        case WGPSearch:
            root = WGPSearchRoot(v);
            break;
        case WGPChat:
            root = (WGPIs(v,@"MMGrowTextView") || [v isKindOfClass:UIButton.class]) ? v : WGPEditorForTool(v);
            break;
        case WGPComment:
            root = WGPEditorForTool(v) ?: v;
            break;
        case WGPBubble:
            root = WGPBubbleRoot(v);
            break;
        case WGPReply: root = v; break;
        case WGPAnchored: root = WGPChild(v,@"menuBackdropView") ?: v; break;
        case WGPScrollSheet: root = WGPChild(v,@"containerView"); break;
        case WGPPageSheet: root = WGPChild(v,@"containerBgView"); break;
        case WGPMenu:
            if (WGPIs(v,@"MainFrameActionFloatView")) root = WGPIvarView(v,"m_viewContent");
            else if (WGPIs(v,@"CustomSubMenuFloatView")) root = WGPIvarView(v,"m_contentView");
            else if (WGPIs(v,@"WCOperateFloatView")) root = WGPIvarView(v,"m_clipView") ?: v;
            else root = WGPChild(v,@"menuItemContainerView") ?: v;
            break;
        case WGPPanel: root = v; break;
    }
    if (!WGPValidSurface(root,role)) return nil;
    if (role == WGPBubble || role == WGPReply) return root;
    if (!*nativeOut) {
        BOOL ambiguous = NO;
        UIView *found = (role == WGPButton && WGPIs(v,@"ChatBotBlurButton")) ? WGPChild(v,@"blurView") : nil;
        if (!found) found = WGPFind(root,&ambiguous);
        if (!found && !ambiguous && (role == WGPMenu || role == WGPBar) && root != v)
            found = WGPFind(v,&ambiguous);
        if (ambiguous && role == WGPBar) return nil;
        if (found && WGPAvailable(found) && [found isKindOfClass:UIVisualEffectView.class]) {
            *slot = WGPRead(found,WGPArray) ? WGPArray : WGPDirect;
            *nativeOut = found;
        }
    }
    if (role == WGPBar) {
        if (*nativeOut) return *nativeOut;
        if ([root isKindOfClass:UIVisualEffectView.class]) {
            UIVisualEffectView *e = (UIVisualEffectView *)root;
            if (e.effect || ([e respondsToSelector:@selector(backgroundEffects)] && e.backgroundEffects.count)) return nil;
            *slot = WGPDirect;
        }
    }
    return root;
}

// Used for full-bleed navigation bar carriers that replace native blur in-place.
static void WGPDraw(WGPBinding *b) {
    UIView *v = b.host;
    CGRect rect = v.bounds;
    CGFloat r = v.layer.cornerRadius;
    if (r <= 0 && v.superview.clipsToBounds && CGRectEqualToRect(v.frame,v.superview.bounds)) {
        r = v.superview.layer.cornerRadius;
    }
    [b.glass drawOn:v rect:rect radius:r];
}

static BOOL WGPBarItemEligible(UIView *v) {
    BOOL bar = NO;
    for (UIView *a = v.superview; a; a = a.superview) {
        if ([a isKindOfClass:UINavigationBar.class] || WGPIs(a,@"MMPageSheetNavigationBar")) { bar = YES; break; }
        if ([a isKindOfClass:UIToolbar.class] || WGPExcluded(a)) return NO;
    }
    if (!bar) return NO;
    for (UIView *a in v.subviews) {
        if (WGPIs(a,@"BTLNavigationBarButton") ||
            WGPIs(a,@"NewMainFrameRightTopMenuBtn")) return NO;
        for (UIView *child in a.subviews) {
            if (WGPIs(child,@"BTLNavigationBarButton") ||
                WGPIs(child,@"NewMainFrameRightTopMenuBtn")) return NO;
        }
    }
    return YES;
}

static void WGPRefreshInputToolButtons(UIView *tool, UIView *editor);
static void WGPRefreshInputToolBackdrop(UIView *tool);

static void WGPRefresh(UIView *owner, WGPRole role) {
    WGPBinding *b = objc_getAssociatedObject(owner,&kBinding);
    if (!owner.window) return;
    if (owner.hidden || owner.alpha < 0.01) {
        if (b.platter) b.platter.hidden = YES;
        return;
    }
    if (role == WGPButton && WGPIs(owner,@"NewMainFrameRightTopMenuBtn")) {
        UIView *searchBtn = WGPChild(owner,@"searchButton");
        UIView *addBtn = WGPChild(owner,@"m_addButton");
        if (searchBtn) WGPRefresh(searchBtn, WGPButton);
        if (addBtn) WGPRefresh(addBtn, WGPButton);
        return;
    }
    if (role == WGPButton && WGPIs(owner,@"MMBarItemCustomView")) {
        for (UIView *sub in owner.subviews) {
            if ([sub isKindOfClass:UIButton.class]) WGPRefresh(sub, WGPButton);
        }
        return;
    }
    BOOL avail = (role == WGPSearch) ? WGPSearchAvailable(owner) : WGPAvailable(owner);
    if (!avail ||
        (role == WGPButton && (WGPInsideMenu(owner) || WGPInsideSearchBox(owner))) ||
        (role == WGPChat && WGPInsideSearchBox(owner)) ||
        (role == WGPButton && WGPIs(owner,@"_UIButtonBarButton") && !WGPBarItemEligible(owner))) {
        WGPRelease(owner,b); return;
    }
    if (!WGPGeometry(owner)) return;
    WGPSlot slot = WGPOwned;
    UIView *nativeHost = nil;
    UIView *host = WGPResolve(owner,role,&slot,&nativeHost);
    if (!host && b && b.host && [b.host isDescendantOfView:owner] && ((role == WGPSearch) ? WGPSearchAvailable(b.host) : WGPAvailable(b.host)) && !WGPGeometry(b.host)) return;
    if (b && (!host || b.host != host || b.slot != slot || b.nativeHost != nativeHost)) {
        WGPRelease(owner,b); b = nil;
    }
    if ((role == WGPChat && WGPIs(owner,@"MMInputToolView")) ||
        (role == WGPComment && WGPIs(owner,@"WCCommentInputView"))) {
        WGPRefreshInputToolButtons(owner, host);
    } else if (role == WGPChat && WGPIs(owner,@"MMGrowTextView")) {
        UIView *tool = WGPAncestor(owner, @"MMInputToolView");
        if (tool && tool.window) WGPRefreshInputToolButtons(tool, owner);
    }
    if (!host) return;
    WGPClaim *claim = objc_getAssociatedObject(host,&kClaim);
    if (claim.binding && claim.binding != b) {
        if (role == WGPSearch && [owner isKindOfClass:UITextField.class]) {
            UIView *claimOwner = claim.binding.platter.owner;
            if (claimOwner && claimOwner != owner && claimOwner.window) {
                WGPRefresh(claimOwner, WGPSearch);
            }
        }
        return;
    }
    if (!b) {
        b = [WGPBinding new]; b.host = host; b.nativeHost = nativeHost; b.slot = slot;
        b.glass = [WGPGlass new];
        claim = [WGPClaim new]; claim.binding = b;
        objc_setAssociatedObject(host,&kClaim,claim,OBJC_ASSOCIATION_RETAIN_NONATOMIC);
        objc_setAssociatedObject(owner,&kBinding,b,OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    }
    if (role == WGPSearch && nativeHost && slot != WGPOwned && [nativeHost isKindOfClass:UIVisualEffectView.class]) {
        UIBlurEffect *current = WGPRead(nativeHost, slot);
        BOOL changed = !current || !WGPEqual(current, b.applied);
        if (changed) b.original = current;
        UIUserInterfaceStyle style = nativeHost.traitCollection.userInterfaceStyle;
        if (changed || style != b.style) {
            UIBlurEffect *next = [WGPGlass materialForView:nativeHost];
            if (next) {
                if (!WGPEqual(next, current)) WGPWrite(nativeHost, slot, next);
                b.applied = WGPRead(nativeHost, slot);
                b.style = style;
            }
        }
        WGPPlainBase(b, owner, WGPSearch);
        if (nativeHost.clipsToBounds) nativeHost.clipsToBounds = NO;
        CGFloat r = MIN(nativeHost.bounds.size.width, nativeHost.bounds.size.height) / 2.0;
        [b.glass drawOn:nativeHost rect:nativeHost.bounds radius:r];
        return;
    }
    if (role != WGPBar || slot == WGPOwned) {
        WGPPin(owner,b,role);
        return;
    }
    UIBlurEffect *current = WGPRead(host,slot);
    if (!current && slot != WGPDirect) { WGPRelease(owner,b); return; }
    BOOL changed = !current || !WGPEqual(current,b.applied);
    if (changed) b.original = current;
    UIUserInterfaceStyle style = host.traitCollection.userInterfaceStyle;
    if (changed || style != b.style) {
        UIBlurEffect *next = [WGPGlass materialForView:host];
        if (!next) { WGPRelease(owner,b); return; }
        if (!WGPEqual(next,current)) WGPWrite(host,slot,next);
        b.applied = WGPRead(host,slot);
        b.style = style;
        if (!b.applied) { WGPRelease(owner,b); return; }
    }
    WGPPlainBase(b,owner,WGPBar);
    WGPDraw(b);
}

static void WGPScanInputToolButtons(UIView *node, UIView *tool, UIView *editor, CGRect er, BOOL hasEditor, NSUInteger depth) {
    if (!node || !depth || [node isKindOfClass:WGPPlatter.class] || WGPExcluded(node)) return;
    if (node == editor || WGPIs(node,@"MMGrowTextView") ||
        [node isKindOfClass:UITextView.class] || [node isKindOfClass:UITextField.class]) return;
    if ([node isKindOfClass:UIButton.class]) {
        WGPBinding *eb = objc_getAssociatedObject(node, &kBinding);
        if (node.hidden || node.alpha < 0.05) {
            if (eb.platter) eb.platter.hidden = YES;
            return;
        }
        CGRect br = [node convertRect:node.bounds toView:tool];
        CGFloat bw = br.size.width, bh = br.size.height;
        if (bw >= 20 && bw <= 72 && bh >= 20 && bh <= 56) {
            BOOL aligned = YES;
            if (hasEditor) {
                CGPoint bc = CGPointMake(CGRectGetMidX(br), CGRectGetMidY(br));
                if (CGRectContainsPoint(CGRectInset(er, 2, 2), bc)) aligned = NO;
                if (CGRectGetMaxY(br) < CGRectGetMinY(er) - 10 || CGRectGetMinY(br) > CGRectGetMaxY(er) + 10) aligned = NO;
            }
            if (aligned) {
                WGPRefresh(node, WGPButton);
            } else if (eb) {
                WGPRelease(node, eb);
            }
        }
        return;
    }
    if (node.hidden || node.alpha < 0.05 || node.subviews.count > 32) return;
    for (UIView *sub in node.subviews) {
        WGPScanInputToolButtons(sub, tool, editor, er, hasEditor, depth - 1);
    }
}

static char kToolBgBinding;
static void WGPClearToolBgNode(WGPBinding *tb, UIView *node, UIView *tool, int depth) {
    if (!node || depth <= 0 || node.hidden || [node isKindOfClass:WGPPlatter.class] || WGPExcluded(node)) return;
    if ([node isKindOfClass:UITextView.class] || [node isKindOfClass:UITextField.class] || [node isKindOfClass:UILabel.class]) return;
    NSString *cn = NSStringFromClass(node.class);
    if ([cn containsString:@"GrowTextView"]) return;
    if (node == tool) {
        WGPClearSkin(tb, node);
        [tb lockSkinView:node];
    } else {
        CGRect r = [node convertRect:node.bounds toView:tool];
        CGSize ts = tool.bounds.size;
        BOOL wideBg = ts.width > 0 && r.size.width >= ts.width * 0.85 && r.size.height >= 24 && r.size.height <= ts.height + 4;
        BOOL sepLine = ts.width > 0 && r.size.width >= ts.width * 0.80 && r.size.height <= 2.0;
        BOOL namedBg = [cn containsString:@"Background"] || [cn containsString:@"BgView"] || [cn containsString:@"ToolView"];
        BOOL quickPill = (r.size.height >= 20 && r.size.height <= 44 && r.size.width >= 40 && r.size.width <= 150 &&
                          (node.layer.cornerRadius >= 8 || [node isKindOfClass:UICollectionViewCell.class] || [cn containsString:@"Quick"]));
        if (quickPill) {
            UIUserInterfaceStyle st = tool.traitCollection.userInterfaceStyle;
            UIColor *pillFill = (st == UIUserInterfaceStyleDark)
                ? [UIColor colorWithWhite:1.0 alpha:0.14]
                : [UIColor colorWithWhite:1.0 alpha:0.32];
            if (WGPHasVisibleFill(node)) node.backgroundColor = pillFill;
            if ([node isKindOfClass:UICollectionViewCell.class]) {
                UIView *cv = ((UICollectionViewCell *)node).contentView;
                if (WGPHasVisibleFill(cv)) cv.backgroundColor = pillFill;
            }
            if ([node isKindOfClass:UIButton.class]) {
                [(UIButton *)node setBackgroundImage:nil forState:UIControlStateNormal];
            }
        } else if (![node isKindOfClass:UIControl.class] && ![cn containsString:@"Button"]) {
            if (sepLine) {
                WGPClearSkin(tb, node);
                [tb lockSkinView:node];
                if (!node.subviews.count) WGPFadeLeaf(tb, node);
            } else if (wideBg || namedBg) {
                WGPClearSkin(tb, node);
                [tb lockSkinView:node];
                if ([node isKindOfClass:UIImageView.class]) {
                    WGPClearImage(tb, (UIImageView *)node);
                    if (!node.subviews.count) WGPFadeLeaf(tb, node);
                }
            }
        }
    }
    if (node.subviews.count > 40) return;
    for (UIView *sub in node.subviews) {
        WGPClearToolBgNode(tb, sub, tool, depth - 1);
    }
}

static void WGPRefreshInputToolBackdrop(UIView *tool) {
    if (!tool || !tool.window || tool.hidden || tool.alpha < 0.05) return;
    CGSize ts = tool.bounds.size;
    CGSize win = tool.window.bounds.size;
    if (ts.width < win.width * 0.85 || ts.height < 40 || ts.height > MIN(320, win.height * 0.45)) return;
    WGPBinding *tb = objc_getAssociatedObject(tool, &kToolBgBinding);
    if (!tb) {
        tb = [WGPBinding new];
        tb.host = tool;
        tb.glass = [WGPGlass new];
        objc_setAssociatedObject(tool, &kToolBgBinding, tb, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    }
    WGPPlatter *p = tb.platter;
    if (!p) {
        tb.platter = p = WGPCreatePlatter(tool.bounds, tool, NO);
    }
    UIUserInterfaceStyle style = tool.traitCollection.userInterfaceStyle;
    [p ensureBody];
    if (!p.body.effect || p.style != style || !WGPEqual(p.body.effect, tb.applied)) {
        p.body.effect = [WGPGlass ultraThinMaterialForView:tool];
        p.style = style;
        tb.applied = (UIBlurEffect *)p.body.effect;
    }
    if (!p.body.effect) return;
    p.body.hidden = NO;
    p.clipsToBounds = NO;
    p.backgroundColor = UIColor.clearColor;
    CGRect frame = tool.bounds;
    if (!CGRectEqualToRect(p.frame, frame)) p.frame = frame;
    CGFloat radius = 20.0;
    if (!CGRectEqualToRect(p.body.frame, p.bounds)) p.body.frame = p.bounds;
    p.body.layer.cornerCurve = kCACornerCurveContinuous;
    p.body.layer.maskedCorners = kCALayerMinXMinYCorner | kCALayerMaxXMinYCorner;
    if (p.body.layer.cornerRadius != radius) p.body.layer.cornerRadius = radius;
    if (p.superview != tool) [tool insertSubview:p atIndex:0];
    else if (tool.subviews.firstObject != p) [tool sendSubviewToBack:p];
    if (p.hidden) p.hidden = NO;
    if (p.alpha != 1.0) p.alpha = 1.0;

    // Clear solid white/grey backgrounds on MMInputToolView and its wide background layers.
    WGPClearToolBgNode(tb, tool, tool, 6);
    const char *bgIvars[] = {"_toolView", "m_keyboardBackgroundView", "_fakeTextBackgroundView"};
    for (size_t i = 0; i < sizeof(bgIvars) / sizeof(bgIvars[0]); i++) {
        UIView *bv = WGPIvarView(tool, bgIvars[i]);
        if (bv) {
            WGPClearSkin(tb, bv);
            [tb lockSkinView:bv];
            if ([bv isKindOfClass:UIImageView.class]) WGPClearImage(tb, (UIImageView *)bv);
        }
    }
    UIView *bgImg = WGPChild(tool, @"inputBackgroundImageView");
    if (bgImg) {
        WGPClearSkin(tb, bgImg);
        [tb lockSkinView:bgImg];
        if ([bgImg isKindOfClass:UIImageView.class]) WGPClearImage(tb, (UIImageView *)bgImg);
        if (!bgImg.subviews.count) WGPFadeLeaf(tb, bgImg);
    }
    UIView *fullImg = WGPChild(tool, @"inputFullImageView");
    if (fullImg) {
        WGPClearSkin(tb, fullImg);
        [tb lockSkinView:fullImg];
        if ([fullImg isKindOfClass:UIImageView.class]) WGPClearImage(tb, (UIImageView *)fullImg);
        if (!fullImg.subviews.count) WGPFadeLeaf(tb, fullImg);
    }
    if (tool.clipsToBounds) tool.clipsToBounds = NO;
    CGRect glassRect = CGRectMake(0, 1.0, p.bounds.size.width, p.bounds.size.height + 24.0);
    [tb.glass drawOn:p rect:glassRect radius:radius shadow:YES];
}

static void WGPScanQuickPillButtons(UIView *node, UIView *tool, int depth) {
    if (!node || depth <= 0 || node.hidden || node.alpha < 0.05 ||
        [node isKindOfClass:WGPPlatter.class] || WGPExcluded(node)) return;
    if (node != tool && ([node isKindOfClass:UIButton.class] || [node isKindOfClass:UICollectionViewCell.class])) {
        CGRect r = [node convertRect:node.bounds toView:tool];
        if (r.size.width >= 36 && r.size.width <= 145 &&
            r.size.height >= 20 && r.size.height <= 42 &&
            r.origin.y >= -4 && r.origin.y <= 52) {
            WGPRefresh(node, WGPButton);
            return;
        }
    }
    if (node.subviews.count > 40) return;
    for (UIView *sub in node.subviews) {
        WGPScanQuickPillButtons(sub, tool, depth - 1);
    }
}

static void WGPRefreshInputToolButtons(UIView *tool, UIView *editor) {
    if (!tool || !tool.window) return;
    WGPRefreshInputToolBackdrop(tool);
    WGPScanQuickPillButtons(tool, tool, 6);
    const char *btnIvars[] = {"_inputModeChangeButton", "_expressionButton", "_attachmentButton"};
    BOOL hitIvar = NO;
    for (size_t i = 0; i < sizeof(btnIvars) / sizeof(btnIvars[0]); i++) {
        UIView *btn = WGPIvarView(tool, btnIvars[i]);
        if (!btn || ![btn isKindOfClass:UIButton.class] || !btn.window) continue;
        hitIvar = YES;
        WGPBinding *eb = objc_getAssociatedObject(btn, &kBinding);
        if (btn.hidden || btn.alpha < 0.05) {
            if (eb.platter) eb.platter.hidden = YES;
        } else if (WGPGeometry(btn)) {
            WGPRefresh(btn, WGPButton);
        }
    }
    UIView *rec = WGPIvarView(tool, "_recordButton") ?: WGPChild(tool, @"recordButton");
    if (rec && [rec isKindOfClass:UIButton.class] && rec.window) {
        WGPBinding *rb = objc_getAssociatedObject(rec, &kBinding);
        if (rec.hidden || rec.alpha < 0.05) {
            if (rb.platter) rb.platter.hidden = YES;
        } else if (WGPGeometry(rec)) {
            WGPRefresh(rec, WGPChat);
        }
    }
    if (hitIvar) return;
    BOOL hasEditor = (editor && editor != tool && [editor isDescendantOfView:tool] && WGPGeometry(editor));
    CGRect er = hasEditor ? [editor convertRect:editor.bounds toView:tool] : CGRectZero;
    UIView *toolRow = WGPIvarView(tool, "_toolView") ?: tool;
    WGPScanInputToolButtons(toolRow, tool, editor, er, hasEditor, 4);
}

// Each trampoline closes over its OWN original IMP. Super calls and inherited
// methods must not redispatch to the most-derived replacement. Never modify UIView.
static void WGPWatch(Class cls, SEL sel, WGPRole role) {
    Method method = class_getInstanceMethod(cls,sel);
    if (!method || method_getNumberOfArguments(method) != 2) return;
    char type[8] = {0};
    method_getReturnType(method,type,sizeof(type));
    if (type[0] != 'v') return;
    IMP original = method_getImplementation(method);
    BOOL movement = sel == @selector(didMoveToWindow);
    IMP replacement = imp_implementationWithBlock(^(UIView *v) {
        BOOL nested = objc_getAssociatedObject(v,&kBusy) != nil;
        if (nested || !NSThread.isMainThread) {
            ((void (*)(id,SEL))original)(v,sel); return;
        }
        objc_setAssociatedObject(v,&kBusy,@YES,OBJC_ASSOCIATION_RETAIN_NONATOMIC);
        @try {
            ((void (*)(id,SEL))original)(v,sel);
            if (v.window) {
                [UIView performWithoutAnimation:^{
                    [CATransaction begin]; [CATransaction setDisableActions:YES];
                    @try { WGPRefresh(v,role); }
                    @finally { [CATransaction commit]; }
                }];
                if (movement) [v setNeedsLayout];
            }
        } @finally {
            objc_setAssociatedObject(v,&kBusy,nil,OBJC_ASSOCIATION_RETAIN_NONATOMIC);
        }
    });
    if (replacement) class_replaceMethod(cls,sel,replacement,method_getTypeEncoding(method));
}

static void WGPWatchVisibility(Class cls) {
    Method hm = class_getInstanceMethod(cls, @selector(setHidden:));
    if (hm && method_getNumberOfArguments(hm) == 3) {
        IMP origH = method_getImplementation(hm);
        IMP repH = imp_implementationWithBlock(^(UIView *v, BOOL hidden) {
            ((void (*)(id,SEL,BOOL))origH)(v, @selector(setHidden:), hidden);
            if (!NSThread.isMainThread) return;
            WGPBinding *b = objc_getAssociatedObject(v, &kBinding);
            if (b.platter) b.platter.hidden = hidden || v.alpha < 0.05;
        });
        if (repH) class_replaceMethod(cls, @selector(setHidden:), repH, method_getTypeEncoding(hm));
    }
    Method am = class_getInstanceMethod(cls, @selector(setAlpha:));
    if (am && method_getNumberOfArguments(am) == 3) {
        IMP origA = method_getImplementation(am);
        IMP repA = imp_implementationWithBlock(^(UIView *v, CGFloat alpha) {
            ((void (*)(id,SEL,CGFloat))origA)(v, @selector(setAlpha:), alpha);
            if (!NSThread.isMainThread) return;
            WGPBinding *b = objc_getAssociatedObject(v, &kBinding);
            if (b.platter) {
                b.platter.alpha = alpha;
                b.platter.hidden = v.hidden || alpha < 0.05;
            }
        });
        if (repA) class_replaceMethod(cls, @selector(setAlpha:), repA, method_getTypeEncoding(am));
    }
    Method fm = class_getInstanceMethod(cls, @selector(setFrame:));
    if (fm && method_getNumberOfArguments(fm) == 3) {
        IMP origF = method_getImplementation(fm);
        IMP repF = imp_implementationWithBlock(^(UIView *v, CGRect frame) {
            CGRect old = v.frame;
            ((void (*)(id,SEL,CGRect))origF)(v, @selector(setFrame:), frame);
            if (!NSThread.isMainThread) return;
            WGPBinding *b = objc_getAssociatedObject(v, &kBinding);
            if (b.platter && b.platter.superview == v.superview && b.host == v) {
                CGFloat dx = frame.origin.x - old.origin.x;
                CGFloat dy = frame.origin.y - old.origin.y;
                if (fabs(dx) > 0.01 || fabs(dy) > 0.01) {
                    CGRect pf = b.platter.frame;
                    pf.origin.x += dx;
                    pf.origin.y += dy;
                    b.platter.frame = pf;
                }
                if (fabs(frame.size.width - old.size.width) > 1.0 || fabs(frame.size.height - old.size.height) > 1.0) {
                    [v setNeedsLayout];
                }
            }
        });
        if (repF) class_replaceMethod(cls, @selector(setFrame:), repF, method_getTypeEncoding(fm));
    }
}

static void WGPWatchSearchStyle(Class cls) {
    for (NSString *selName in @[@"setUnactiveStyle", @"setUnactiveStyleWithEnableRestore",
                                @"setUnactiveStyleWithEnableRestoreNoRightBarButton", @"restore"]) {
        SEL sel = NSSelectorFromString(selName);
        if (sel) WGPWatch(cls, sel, WGPSearch);
    }
    for (NSString *selName in @[@"setBackgroundColor:", @"setSearchBoxContainerColor:", @"traitCollectionDidChange:"]) {
        SEL sel = NSSelectorFromString(selName);
        Method m = sel ? class_getInstanceMethod(cls, sel) : NULL;
        if (!m || method_getNumberOfArguments(m) != 3) continue;
        char type[8] = {0};
        method_getReturnType(m, type, sizeof(type));
        if (type[0] != 'v') continue;
        IMP orig = method_getImplementation(m);
        IMP rep = imp_implementationWithBlock(^(UIView *v, id arg) {
            BOOL nested = objc_getAssociatedObject(v, &kBusy) != nil;
            if (nested || !NSThread.isMainThread) {
                ((void (*)(id,SEL,id))orig)(v, sel, arg); return;
            }
            objc_setAssociatedObject(v, &kBusy, @YES, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
            @try {
                ((void (*)(id,SEL,id))orig)(v, sel, arg);
                if (v.window) {
                    [UIView performWithoutAnimation:^{
                        [CATransaction begin]; [CATransaction setDisableActions:YES];
                        @try { WGPRefresh(v, WGPSearch); }
                        @finally { [CATransaction commit]; }
                    }];
                }
            } @finally {
                objc_setAssociatedObject(v, &kBusy, nil, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
            }
        });
        if (rep) class_replaceMethod(cls, sel, rep, method_getTypeEncoding(m));
    }
}

static void WGPWatchBubble(Class cls) {
    Method pm = class_getInstanceMethod(cls, @selector(prepareForReuse));
    if (pm && method_getNumberOfArguments(pm) == 2) {
        IMP origP = method_getImplementation(pm);
        IMP repP = imp_implementationWithBlock(^(UIView *v) {
            if (NSThread.isMainThread) {
                WGPBinding *b = objc_getAssociatedObject(v, &kBinding);
                if (b.platter) b.platter.hidden = YES;
                UIView *reply = WGPIvarView(v, "m_msgReplyView") ?: WGPChild(v, @"getReferView");
                if (reply) {
                    WGPBinding *rb = objc_getAssociatedObject(reply, &kBinding);
                    if (rb.platter) rb.platter.hidden = YES;
                }
            }
            ((void (*)(id,SEL))origP)(v, @selector(prepareForReuse));
        });
        if (repP) class_replaceMethod(cls, @selector(prepareForReuse), repP, method_getTypeEncoding(pm));
    }
}

static void WGPRegister(WGPRole role, NSArray<NSString *> *names) {
    for (NSString *name in names) {
        Class cls = NSClassFromString(name);
        if (!cls || cls == UIView.class || ![cls isSubclassOfClass:UIView.class]) continue;
        WGPWatch(cls,@selector(layoutSubviews),role);
        WGPWatch(cls,@selector(didMoveToWindow),role);
        if (role != WGPBubble) WGPWatchVisibility(cls);
        if (role == WGPBubble && [name isEqualToString:@"CommonMessageCellView"]) {
            WGPWatchBubble(cls);
        } else if (role == WGPSearch && [name isEqualToString:@"WCSearchBar"]) {
            WGPWatchSearchStyle(cls);
        }
    }
}

void WGPInstall(void) {
    NSBundle *bundle = NSBundle.mainBundle;
    if (![bundle.bundleIdentifier isEqualToString:@"com.tencent.xin"] ||
        ![[bundle objectForInfoDictionaryKey:@"CFBundleShortVersionString"] isEqual:@"8.0.81"]) return;
    static dispatch_once_t once;
    dispatch_once(&once, ^{
        for (NSString *sfName in @[@"UISearchTextField", @"UISearchBarTextField"]) {
            Class searchFieldCls = NSClassFromString(sfName);
            if (searchFieldCls && [searchFieldCls isSubclassOfClass:UIView.class]) {
                WGPWatch(searchFieldCls,@selector(layoutSubviews),WGPSearch);
                WGPWatch(searchFieldCls,@selector(didMoveToWindow),WGPSearch);
            }
        }
        WGPRegister(WGPButton,@[@"_UIButtonBarButton",@"NewMainFrameRightTopMenuBtn",@"MMBarItemCustomView",@"WCCustomNavigationBarItemContentView",@"MMBarButton"]);
        WGPRegister(WGPSearch,@[@"MMUISearchBar",@"WCSearchBar"]);
        WGPRegister(WGPChat,@[@"MMInputToolView",@"MMGrowTextView"]);
        WGPRegister(WGPComment,@[@"WCCommentInputView"]);
        WGPRegister(WGPBubble,@[@"CommonMessageCellView",@"TextMessageCellView",@"VoiceMessageCellView"]);
        WGPRegister(WGPAnchored,@[@"MMAnchoredMenuOverlayView"]);
        WGPRegister(WGPMenu,@[@"MMMenuContentView",@"MainFrameActionFloatView",@"CustomSubMenuFloatView",@"WCOperateFloatView"]);
        WGPRegister(WGPScrollSheet,@[@"MMScrollActionSheet"]);
        WGPRegister(WGPPanel,@[@"MMHookUIAlertView"]);
    });
}

__attribute__((constructor)) static void WGPStart(void) {
    @autoreleasepool { WGPInstall(); }
}

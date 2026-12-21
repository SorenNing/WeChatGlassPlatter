// Included by WeChatGlassPlatter.m after carrier helpers and WGPFrameMatches.
// 0.1.7: exact full-container search box matching (home MMUISearchBar & global
// WCSearchBar), safe background clearing, and no duplicate glass inside search.

static BOOL WGPHasVisibleFill(UIView *v);
static void WGPRefresh(UIView *owner, WGPRole role);
static void WGPRelease(UIView *owner, WGPBinding *b);

static UIView *WGPAncestor(UIView *v, NSString *name) {
    Class cls = NSClassFromString(name);
    if (!cls) return nil;
    for (UIView *p = v.superview; p; p = p.superview) {
        if ([p isKindOfClass:cls]) return p;
    }
    return nil;
}

static BOOL WGPInNavBar(UIView *v) {
    for (UIView *a = v.superview; a; a = a.superview) {
        if ([a isKindOfClass:UINavigationBar.class] || WGPIs(a, @"MMUINavigationBar") ||
            WGPIs(a, @"WCCustomNavigationBar") || WGPIs(a, @"MMPageSheetNavigationBar") ||
            WGPIs(a, @"NewMainFrameRightTopMenuBtn") || WGPIs(a, @"MMBarItemCustomView")) return YES;
        if ([a isKindOfClass:UIToolbar.class]) return NO;
    }
    return NO;
}

static BOOL WGPInsideMenu(UIView *v) {
    if (WGPIs(v, @"RightTopMenuItemBtn") || WGPIs(v, @"MMMenuItemView")) return YES;
    for (UIView *a = v.superview; a; a = a.superview) {
        if (WGPIs(a, @"MainFrameActionFloatView") || WGPIs(a, @"MMMenuContentView") ||
            WGPIs(a, @"CustomSubMenuFloatView") || WGPIs(a, @"MMAnchoredMenuOverlayView") ||
            WGPIs(a, @"WCOperateFloatView")) return YES;
    }
    return NO;
}

static UIView *WGPIvarView(UIView *owner, const char *ivarName) {
    if (!owner || !ivarName) return nil;
    Ivar iv = class_getInstanceVariable(owner.class, ivarName);
    if (!iv) return nil;
    const char *t = ivar_getTypeEncoding(iv);
    if (!t || t[0] != '@') return nil;
    id value = object_getIvar(owner, iv);
    return ([value isKindOfClass:UIView.class] && value != owner && [value isDescendantOfView:owner]) ? value : nil;
}

static BOOL WGPFieldSize(UIView *v, UIView *outer, BOOL search) {
    if (!v || !WGPGeometry(v) || !WGPAvailable(v)) return NO;
    CGSize s = v.bounds.size;
    return s.width >= MAX(72, outer.bounds.size.width * (search ? 0.32 : 0.25)) &&
           s.height >= 20 && s.height <= (search ? 96 : 260) &&
           s.width <= outer.bounds.size.width + 2;
}

static UIView *WGPFieldDescendant(UIView *view, Class type, int depth) {
    if (!view || !type || !depth || view.subviews.count > 40) return nil;
    for (UIView *v in view.subviews) {
        if (v.hidden || WGPExcluded(v) || [v isKindOfClass:UIButton.class] ||
            [v isKindOfClass:UIVisualEffectView.class] || [v isKindOfClass:WGPPlatter.class]) continue;
        if ([v isKindOfClass:type] && WGPGeometry(v)) return v;
        UIView *found = WGPFieldDescendant(v, type, depth - 1);
        if (found) return found;
    }
    return nil;
}

static UIView *WGPEditorForTool(UIView *tool) {
    UIView *grow = WGPChild(tool, @"getGrowTextView");
    UIView *text = WGPChild(tool, @"textView");
    if (!WGPIs(grow, @"MMGrowTextView")) {
        grow = WGPIs(text, @"MMGrowTextView") ? text : WGPAncestor(text, @"MMGrowTextView");
    }
    if (!grow) grow = WGPFieldDescendant(tool, NSClassFromString(@"MMGrowTextView"), 4);
    if (!grow && [text isKindOfClass:UITextView.class]) grow = text;
    if (!grow) grow = WGPFieldDescendant(tool, UITextView.class, 4);
    if (!grow || ![grow isDescendantOfView:tool] || !WGPFieldSize(grow, tool, NO)) return nil;
    for (UIView *a = grow; a && a != tool; a = a.superview) {
        if (a.hidden) return nil;
    }
    return grow;
}

static BOOL WGPInsideSearchBox(UIView *v) {
    UIView *bar = WGPAncestor(v, @"WCSearchBar") ?: WGPAncestor(v, @"UISearchBar");
    if (!bar) return NO;
    if ([bar isKindOfClass:UISearchBar.class]) return YES;
    // Inside WCSearchBar / WCWebSearchBar: keep only the leftmost "<" back button glassed;
    // suppress nested glass on inner mic/clear/action buttons so the outer search pill is clean.
    CGRect inBar = [v convertRect:v.bounds toView:bar];
    if (CGRectGetMidX(inBar) < 56) return NO;
    return YES;
}

static void WGPFindSearchBgBox(UIView *node, UIView *bar, CGFloat winW, NSUInteger depth, UIView **best, CGFloat *bestArea) {
    if (!node || !depth || node.hidden || [node isKindOfClass:WGPPlatter.class] || WGPExcluded(node)) return;
    if (node != bar && ![node isKindOfClass:UIControl.class] && ![node isKindOfClass:UILabel.class] &&
        ![node isKindOfClass:UITextField.class] && ![node isKindOfClass:UITextView.class] && WGPGeometry(node)) {
        CGSize s = node.bounds.size;
        CGRect inBar = [node convertRect:node.bounds toView:bar];
        BOOL alreadyOwned = (objc_getAssociatedObject(node, &kClaim) != nil);
        BOOL styled = alreadyOwned || WGPHasVisibleFill(node) || node.layer.cornerRadius >= 4 || [node isKindOfClass:UIImageView.class];
        if (styled && s.width >= MAX(160, bar.bounds.size.width * 0.50) && s.width <= winW - 8 &&
            s.height >= 28 && s.height <= 60 && CGRectGetMinX(inBar) >= -4) {
            CGFloat area = s.width * s.height;
            if (area > *bestArea) {
                *bestArea = area;
                *best = node;
            }
        }
    }
    if (node.subviews.count > 48) return;
    for (UIView *sub in node.subviews) {
        WGPFindSearchBgBox(sub, bar, winW, depth - 1, best, bestArea);
    }
}

static UIView *WGPVisibleWCSearchBarSibling(UIView *field) {
    Class wcCls = NSClassFromString(@"WCSearchBar");
    if (!wcCls) return nil;
    UIView *p = field.superview;
    for (int up = 0; up < 3 && p; up++, p = p.superview) {
        if ([p isKindOfClass:wcCls] && !p.hidden && p.alpha > 0.01) return p;
        for (UIView *sib in p.subviews) {
            if (sib != field && [sib isKindOfClass:wcCls] && !sib.hidden && sib.alpha > 0.01) return sib;
        }
        if ([p isKindOfClass:UISearchBar.class]) break;
    }
    return nil;
}

static UIView *WGPSearchBoxForField(UIView *field, UIView *bar) {
    if (!field || !bar) return field;
    CGFloat winW = bar.window ? bar.window.bounds.size.width : 430;
    UIView *best = field;
    for (UIView *p = field.superview; p && p != bar; p = p.superview) {
        if (!WGPGeometry(p) || !WGPSearchAvailable(p)) break;
        CGSize s = p.bounds.size;
        if (s.height <= 60 && s.width >= field.bounds.size.width && s.width <= winW - 8) {
            best = p;
        }
    }
    return best;
}

static UIView *WGPSearchRoot(UIView *bar) {
    if ([bar isKindOfClass:UITextField.class]) {
        if (WGPAncestor(bar, @"WCSearchBar")) return nil;
        UIView *overlayBar = WGPVisibleWCSearchBarSibling(bar);
        if (overlayBar) {
            [overlayBar setNeedsLayout];
            return nil;
        }
        CGSize s = bar.bounds.size;
        return (WGPGeometry(bar) && WGPSearchAvailable(bar) && s.width >= 72 && s.height >= 20 && s.height <= 96) ? bar : nil;
    }
    if ([bar isKindOfClass:UISearchBar.class]) {
        UIView *f = WGPChild(bar, @"getTextField");
        if (![f isKindOfClass:UITextField.class]) f = WGPChild(bar, @"searchTextField");
        if (![f isKindOfClass:UITextField.class]) f = WGPFieldDescendant(bar, UITextField.class, 5);
        if (!f || !WGPGeometry(f) || !WGPSearchAvailable(f)) return nil;
        // Let UISearchTextField / UISearchBarTextField handle itself directly without kClaim contention.
        if (WGPIs(f, @"UISearchTextField") || WGPIs(f, @"UISearchBarTextField")) return nil;
        return WGPSearchBoxForField(f, bar);
    }
    // For WCSearchBar / WCWebSearchBar: first find the actual outer rounded search pill
    // (including home WCSearchBar's 406x33 white UIView nested inside two UIStackViews).
    CGFloat winW = bar.window ? bar.window.bounds.size.width : 430;
    UIView *grayBox = nil;
    CGFloat bestArea = 0;
    WGPFindSearchBgBox(bar, bar, winW, 6, &grayBox, &bestArea);
    if (grayBox && WGPSearchAvailable(grayBox)) return grayBox;
    // Fallback: climb from textField/textView without wrapping the full-width bar.
    UIView *tf = WGPIvarView(bar, "_textField") ?: WGPIvarView(bar, "_textView");
    if (!tf) tf = WGPChild(bar, @"textField") ?: WGPChild(bar, @"textView");
    if (!tf) tf = WGPFieldDescendant(bar, UITextField.class, 6);
    if (tf && WGPGeometry(tf) && WGPSearchAvailable(tf)) {
        return WGPSearchBoxForField(tf, bar);
    }
    return nil;
}

static UIView *WGPBackingView(UIView *grow) {
    if (!WGPIs(grow, @"MMGrowTextView")) return nil;
    return WGPIvarView(grow, "_backgroundView");
}

static BOOL WGPCoversField(UIView *item, UIView *field) {
    if (!item || !field || item.window != field.window || item.hidden) return NO;
    CGRect r = [item convertRect:item.bounds toView:field], f = field.bounds;
    return r.size.width >= f.size.width * 0.72 && r.size.width <= f.size.width + 24 &&
           r.size.height >= f.size.height * 0.55 && r.size.height <= f.size.height + 24 &&
           fabs(CGRectGetMidX(r) - CGRectGetMidX(f)) <= 14 &&
           fabs(CGRectGetMidY(r) - CGRectGetMidY(f)) <= 12;
}

static BOOL WGPHasVisibleFill(UIView *v) {
    if (!v) return NO;
    WGPClaim *claim = objc_getAssociatedObject(v, &kClaim);
    WGPBinding *cb = claim.binding;
    if (cb && ([cb.fills objectForKey:v] || [cb.borders objectForKey:v] ||
               cb.savedButtonBgImages.count || cb.clearedConfigBackground)) {
        return YES;
    }
    UIColor *fill = v.backgroundColor;
    if (fill && CGColorGetAlpha([fill resolvedColorWithTraitCollection:v.traitCollection].CGColor) > 0.02) return YES;
    if (v.layer.backgroundColor && CGColorGetAlpha(v.layer.backgroundColor) > 0.02) return YES;
    if (v.layer.borderWidth > 0.1) return YES;
    if ([v isKindOfClass:UIButton.class]) {
        UIButton *btn = (UIButton *)v;
        if ([btn backgroundImageForState:UIControlStateNormal] ||
            [btn backgroundImageForState:UIControlStateDisabled]) return YES;
        UIBackgroundConfiguration *bg = btn.configuration.background;
        if (bg && (bg.visualEffect || (bg.backgroundColor &&
            CGColorGetAlpha([bg.backgroundColor resolvedColorWithTraitCollection:btn.traitCollection].CGColor) > 0.02))) {
            return YES;
        }
    }
    return NO;
}

static void WGPClearSkin(WGPBinding *b, UIView *v) {
    if (!v || [v isKindOfClass:UIVisualEffectView.class] || [v isKindOfClass:WGPPlatter.class] || WGPExcluded(v)) return;
    UIColor *fill = v.backgroundColor;
    if (fill && CGColorGetAlpha([fill resolvedColorWithTraitCollection:v.traitCollection].CGColor) > 0.001) {
        if (!b.fills) b.fills = [NSMapTable weakToStrongObjectsMapTable];
        if (![b.fills objectForKey:v]) [b.fills setObject:fill forKey:v];
        v.backgroundColor = UIColor.clearColor;
    }
    if (v.layer.backgroundColor && CGColorGetAlpha(v.layer.backgroundColor) > 0.001) {
        if (!b.fills) b.fills = [NSMapTable weakToStrongObjectsMapTable];
        if (![b.fills objectForKey:v]) [b.fills setObject:[UIColor colorWithCGColor:v.layer.backgroundColor] forKey:v];
        v.layer.backgroundColor = UIColor.clearColor.CGColor;
    }
    if (v.layer.borderWidth > 0) {
        if (!b.borders) b.borders = [NSMapTable weakToStrongObjectsMapTable];
        if (![b.borders objectForKey:v]) [b.borders setObject:@(v.layer.borderWidth) forKey:v];
        v.layer.borderWidth = 0;
    }
}

static void WGPClearImage(WGPBinding *b, UIImageView *iv) {
    if (!iv || !iv.image || [iv isKindOfClass:WGPPlatter.class] || WGPExcluded(iv)) return;
    if (!b.images) b.images = [NSMapTable weakToStrongObjectsMapTable];
    if (![b.images objectForKey:iv]) [b.images setObject:iv.image forKey:iv];
    iv.image = nil;
}

static void WGPFadeLeaf(WGPBinding *b, UIView *v) {
    if (!v || v.alpha <= 0 || [v isKindOfClass:WGPPlatter.class] || WGPExcluded(v)) return;
    if (!b.faded) b.faded = [NSMapTable weakToStrongObjectsMapTable];
    if (![b.faded objectForKey:v]) [b.faded setObject:@(v.alpha) forKey:v];
    v.alpha = 0;
}

static void WGPClearSearchBgTree(WGPBinding *b, UIView *node, UIView *root, NSUInteger depth) {
    if (!node || !depth || [node isKindOfClass:WGPPlatter.class] || WGPExcluded(node)) return;
    if (node.subviews.count > 40) return;
    CGSize rs = root.bounds.size;
    for (UIView *sub in node.subviews) {
        if ([sub isKindOfClass:WGPPlatter.class] || [sub isKindOfClass:UILabel.class] ||
            [sub isKindOfClass:UIControl.class] || [sub isKindOfClass:UIVisualEffectView.class]) continue;
        NSString *n = NSStringFromClass(sub.class);
        CGRect sr = [sub convertRect:sub.bounds toView:root];
        BOOL fullBox = rs.width > 0 && rs.height > 0 &&
            sr.size.width >= rs.width * 0.55 && sr.size.height >= rs.height * 0.55;
        BOOL namedBg = [n containsString:@"SearchFieldBackground"] || [n containsString:@"RoundedRectBackground"] ||
            [n containsString:@"SearchBarBackground"] ||
            ([n containsString:@"Background"] && !sub.subviews.count) ||
            ([n containsString:@"Backdrop"] && !sub.subviews.count);
        if (namedBg || (fullBox && (WGPHasVisibleFill(sub) || [sub isKindOfClass:UIImageView.class]))) {
            WGPClearSkin(b, sub);
            if ([sub isKindOfClass:UIImageView.class]) WGPClearImage(b, (UIImageView *)sub);
            if (namedBg || !sub.subviews.count) WGPFadeLeaf(b, sub);
            if (sub.subviews.count) WGPClearSearchBgTree(b, sub, root, depth - 1);
        } else {
            WGPClearSearchBgTree(b, sub, root, depth - 1);
        }
    }
}

static void WGPClearSubtreeSkins(WGPBinding *b, UIView *node, UIView *root, NSUInteger depth) {
    if (!node || !depth || [node isKindOfClass:WGPPlatter.class] || WGPExcluded(node)) return;
    NSString *clsName = NSStringFromClass(node.class);
    if ([clsName containsString:@"Dictation"] || [clsName containsString:@"Voice"]) return;
    if (![node isKindOfClass:UILabel.class] && ![node isKindOfClass:UIControl.class]) {
        WGPClearSkin(b, node);
        if ([node isKindOfClass:UIImageView.class]) {
            CGRect r = [node convertRect:node.bounds toView:root];
            if (r.size.width >= root.bounds.size.width * 0.55 && r.size.height >= root.bounds.size.height * 0.55) {
                WGPClearImage(b, (UIImageView *)node);
                WGPFadeLeaf(b, node);
            }
        }
    }
    if (node.subviews.count > 40) return;
    for (UIView *sub in node.subviews) {
        if (sub.hidden) continue;
        NSString *n = NSStringFromClass(sub.class);
        if ([n containsString:@"Selection"] || [n containsString:@"Caret"] || [n containsString:@"Cursor"] ||
            [n containsString:@"Dictation"] || [n containsString:@"Voice"]) continue;
        WGPClearSubtreeSkins(b, sub, root, depth - 1);
    }
}

static BOOL WGPButtonHasPlainBase(UIButton *button) {
    UIBackgroundConfiguration *bg = button.configuration.background;
    if (!bg || bg.image || bg.customView) return NO;
    BOOL colored = bg.backgroundColor &&
        CGColorGetAlpha([bg.backgroundColor resolvedColorWithTraitCollection:button.traitCollection].CGColor) > 0.001;
    return colored || bg.visualEffect != nil;
}

static void WGPClearButtonBase(WGPBinding *b, UIButton *button) {
    UIButtonConfiguration *configuration = [button.configuration copy];
    UIBackgroundConfiguration *background = [configuration.background copy];
    if (!background || background.image || background.customView) return;
    if (!b.savedButtonBackground) b.savedButtonBackground = [background copy];
    background.backgroundColor = UIColor.clearColor;
    background.visualEffect = nil;
    configuration.background = background;
    button.configuration = configuration;
    b.clearedConfigBackground = YES;
}

static void WGPDisableNative(WGPBinding *b) {
    UIView *carrier = b.nativeHost;
    if (!carrier || b.slot == WGPOwned) return;
    UIBlurEffect *current = WGPRead(carrier, b.slot);
    if (current && !b.original) b.original = current;
    if (b.slot == WGPConfig && [carrier isKindOfClass:UIButton.class]) {
        WGPClearButtonBase(b, (UIButton *)carrier);
    } else if (b.slot == WGPArray) {
        ((UIVisualEffectView *)carrier).backgroundEffects = @[];
    } else if (b.slot == WGPDirect) {
        ((UIVisualEffectView *)carrier).effect = nil;
    }
    b.nativeCleared = YES;
}

static void WGPRestoreNative(WGPBinding *b) {
    UIView *carrier = b.nativeHost ?: b.host;
    if (!carrier) return;
    if (b.nativeCleared && b.original && !WGPRead(carrier, b.slot)) {
        if (b.slot == WGPArray) {
            ((UIVisualEffectView *)carrier).backgroundEffects = @[b.original];
        } else if (b.slot == WGPConfig && [carrier isKindOfClass:UIButton.class]) {
            UIButton *button = (UIButton *)carrier;
            UIButtonConfiguration *c = [button.configuration copy];
            UIBackgroundConfiguration *bg = [c.background copy];
            if (bg) {
                bg.visualEffect = b.original;
                c.background = bg;
                button.configuration = c;
            }
        } else if (b.slot == WGPDirect) {
            ((UIVisualEffectView *)carrier).effect = b.original;
        }
    }
    if (b.clearedConfigBackground && b.savedButtonBackground && [carrier isKindOfClass:UIButton.class]) {
        UIButton *button = (UIButton *)carrier;
        UIButtonConfiguration *c = [button.configuration copy];
        UIBackgroundConfiguration *bg = [c.background copy];
        if (bg && WGPEqual(bg.backgroundColor, UIColor.clearColor) && !bg.visualEffect) {
            c.background = b.savedButtonBackground;
            button.configuration = c;
        }
    }
}

static BOOL WGPIsLightColor(UIColor *color, UITraitCollection *traits) {
    if (!color) return NO;
    UIColor *resolved = [color resolvedColorWithTraitCollection:traits];
    CGFloat r = 0, g = 0, b = 0, a = 0;
    if ([resolved getRed:&r green:&g blue:&b alpha:&a]) {
        return a > 0.25 && (0.299 * r + 0.587 * g + 0.114 * b) > 0.72;
    }
    CGFloat w = 0;
    if ([resolved getWhite:&w alpha:&a]) {
        return a > 0.25 && w > 0.72;
    }
    return NO;
}

static void WGPAdaptMenuNode(WGPBinding *b, UIView *node, BOOL lightMode, NSUInteger depth) {
    if (!node || !depth || [node isKindOfClass:WGPPlatter.class] || WGPExcluded(node)) return;
    if ([node isKindOfClass:UILabel.class]) {
        UILabel *label = (UILabel *)node;
        if (lightMode) {
            if (WGPIsLightColor(label.textColor, label.traitCollection)) {
                if (!b.labelColors) b.labelColors = [NSMapTable weakToStrongObjectsMapTable];
                if (![b.labelColors objectForKey:label]) [b.labelColors setObject:label.textColor forKey:label];
                label.textColor = UIColor.labelColor;
            }
        } else if (b.labelColors) {
            UIColor *orig = [b.labelColors objectForKey:label];
            if (orig) label.textColor = orig;
        }
    } else if ([node isKindOfClass:UIButton.class]) {
        UIButton *btn = (UIButton *)node;
        UIColor *tc = [btn titleColorForState:UIControlStateNormal];
        if (lightMode) {
            if (WGPIsLightColor(tc, btn.traitCollection)) {
                if (!b.btnTitleColors) b.btnTitleColors = [NSMapTable weakToStrongObjectsMapTable];
                if (![b.btnTitleColors objectForKey:btn]) [b.btnTitleColors setObject:tc forKey:btn];
                [btn setTitleColor:UIColor.labelColor forState:UIControlStateNormal];
            }
            if (btn.currentImage && btn.currentImage.size.width <= 36 && btn.currentImage.size.height <= 36) {
                if (!b.tintColors) b.tintColors = [NSMapTable weakToStrongObjectsMapTable];
                if (![b.tintColors objectForKey:btn] && btn.tintColor) [b.tintColors setObject:btn.tintColor forKey:btn];
                if (btn.currentImage.renderingMode != UIImageRenderingModeAlwaysTemplate) {
                    [btn setImage:[btn.currentImage imageWithRenderingMode:UIImageRenderingModeAlwaysTemplate]
                         forState:UIControlStateNormal];
                }
                btn.tintColor = UIColor.labelColor;
            }
        } else {
            UIColor *origTitle = [b.btnTitleColors objectForKey:btn];
            if (origTitle) [btn setTitleColor:origTitle forState:UIControlStateNormal];
            UIColor *origTint = [b.tintColors objectForKey:btn];
            if (origTint) btn.tintColor = origTint;
        }
    } else if ([node isKindOfClass:UIImageView.class]) {
        UIImageView *iv = (UIImageView *)node;
        if (iv.image && iv.image.size.width <= 36 && iv.image.size.height <= 36) {
            if (lightMode) {
                if (!b.tintColors) b.tintColors = [NSMapTable weakToStrongObjectsMapTable];
                if (![b.tintColors objectForKey:iv] && iv.tintColor) [b.tintColors setObject:iv.tintColor forKey:iv];
                if (iv.image.renderingMode != UIImageRenderingModeAlwaysTemplate) {
                    iv.image = [iv.image imageWithRenderingMode:UIImageRenderingModeAlwaysTemplate];
                }
                iv.tintColor = UIColor.labelColor;
            } else {
                UIColor *origTint = [b.tintColors objectForKey:iv];
                if (origTint) iv.tintColor = origTint;
            }
        }
    }
    if (node.subviews.count > 64) return;
    for (UIView *sub in node.subviews) WGPAdaptMenuNode(b, sub, lightMode, depth - 1);
}

static void WGPRestoreBackgrounds(WGPBinding *b) {
    for (UIView *v in b.fills.keyEnumerator) {
        if (WGPEqual(v.backgroundColor, UIColor.clearColor)) v.backgroundColor = [b.fills objectForKey:v];
    }
    for (UIView *v in b.borders.keyEnumerator) {
        if (v.layer.borderWidth == 0) v.layer.borderWidth = [b.borders objectForKey:v].doubleValue;
    }
    for (UIImageView *v in b.images.keyEnumerator) {
        if (!v.image) v.image = [b.images objectForKey:v];
    }
    for (UIView *v in b.faded.keyEnumerator) {
        if (v.alpha == 0) v.alpha = [b.faded objectForKey:v].doubleValue;
    }
    for (UILabel *l in b.labelColors.keyEnumerator) {
        l.textColor = [b.labelColors objectForKey:l];
    }
    for (UIButton *btn in b.btnTitleColors.keyEnumerator) {
        [btn setTitleColor:[b.btnTitleColors objectForKey:btn] forState:UIControlStateNormal];
    }
    for (UIView *v in b.tintColors.keyEnumerator) {
        v.tintColor = [b.tintColors objectForKey:v];
    }
    if (b.savedButtonBgImages && [b.host isKindOfClass:UIButton.class]) {
        UIButton *btn = (UIButton *)b.host;
        for (NSNumber *st in b.savedButtonBgImages) {
            UIControlState state = (UIControlState)st.unsignedIntegerValue;
            if (![btn backgroundImageForState:state]) {
                [btn setBackgroundImage:b.savedButtonBgImages[st] forState:state];
            }
        }
    }
}

static CGRect WGPContentRect(UIView *root, UIView *host, CGRect current, NSUInteger depth) {
    if (!depth || root.hidden || root.alpha < 0.05 || [root isKindOfClass:WGPPlatter.class]) return current;
    if ([root isKindOfClass:UILabel.class] && ((UILabel *)root).text.length) {
        CGRect r = [root convertRect:root.bounds toView:host];
        if (r.size.width >= 4 && r.size.height >= 4) {
            current = CGRectIsNull(current) ? r : CGRectUnion(current, r);
        }
    } else if ([root isKindOfClass:UIImageView.class] && ((UIImageView *)root).image) {
        CGRect r = [root convertRect:root.bounds toView:host];
        if (r.size.width >= 6 && r.size.height >= 6 &&
            r.size.width <= host.bounds.size.width + 2 &&
            r.size.height <= host.bounds.size.height + 2) {
            current = CGRectIsNull(current) ? r : CGRectUnion(current, r);
        }
    }
    if ([root isKindOfClass:UIControl.class] && root != host) return current;
    if (root.subviews.count > 40) return current;
    for (UIView *v in root.subviews) current = WGPContentRect(v, host, current, depth - 1);
    return current;
}

static CGRect WGPButtonFrame(UIView *host, BOOL *isCircleOut) {
    *isCircleOut = NO;
    CGRect box = host.bounds, content = CGRectNull;
    BOOL title = NO, image = NO;
    if ([host isKindOfClass:UIButton.class]) {
        UIButton *button = (UIButton *)host;
        title = button.currentTitle.length > 0 || button.currentAttributedTitle.length > 0 ||
                button.configuration.title.length > 0;
        image = button.currentImage != nil || button.configuration.image != nil;
    }
    content = WGPContentRect(host, host, content, 5);
    if (!CGRectIsNull(content)) {
        if (content.size.width > 34) title = YES;
        if (content.size.height <= 44) image = YES;
    }
    if (CGRectIsNull(content) && !title && !image) return CGRectNull;
    if (CGRectIsNull(content) && [host isKindOfClass:UIButton.class]) {
        UIButton *btn = (UIButton *)host;
        BOOL visImg = btn.imageView && !btn.imageView.hidden && btn.imageView.alpha >= 0.05 && !CGRectIsEmpty(btn.imageView.bounds);
        BOOL visLbl = btn.titleLabel && !btn.titleLabel.hidden && btn.titleLabel.alpha >= 0.05 && !CGRectIsEmpty(btn.titleLabel.bounds);
        if (!visImg && !visLbl) return CGRectNull;
    }

    BOOL inNav = WGPInNavBar(host);
    // Skip transparent wide list-row text links (e.g. search history list items
    // with no native chrome) so they stay crisp and uniform without crowding.
    if (!inNav && box.size.width >= 120 && box.size.height <= 44 && !WGPHasVisibleFill(host)) {
        return CGRectNull;
    }
    // Skip hidden/placeholder left-edge feed buttons inside WCTimeLineCellView.
    if (!inNav && WGPAncestor(host, @"WCTimeLineCellView") && box.size.width <= 44 && !title) {
        CGRect wf = host.window ? [host convertRect:box toView:host.window] : box;
        if (CGRectGetMidX(wf) < 60) return CGRectNull;
        // Keep timeline ".." operate button as a crisp compact horizontal pill.
        if (box.size.width > box.size.height + 4) {
            CGFloat w = MAX(36, box.size.width + 4);
            CGFloat h = MAX(24, MIN(28, box.size.height + 4));
            return CGRectMake(CGRectGetMidX(box) - w / 2, CGRectGetMidY(box) - h / 2, w, h);
        }
    }

    BOOL compact = box.size.height <= 58 && box.size.width <= 180;
    if (!compact) return CGRectInset(box, -3, -2);

    CGPoint center = CGRectIsNull(content) ? CGPointMake(CGRectGetMidX(box), CGRectGetMidY(box)) :
        CGPointMake(CGRectGetMidX(content), CGRectGetMidY(content));
    CGFloat width, height;
    if (!title) {
        *isCircleOut = YES;
        if ([host isKindOfClass:UIButton.class]) {
            UIImageView *iv = ((UIButton *)host).imageView;
            if (iv && !iv.hidden && iv.alpha >= 0.05 && iv.image && !CGRectIsEmpty(iv.bounds)) {
                CGRect ir = [iv convertRect:iv.bounds toView:host];
                if (ir.size.width >= 6 && ir.size.height >= 6) {
                    center = CGPointMake(CGRectGetMidX(ir), CGRectGetMidY(ir));
                }
            }
        }
        CGFloat glyph = CGRectIsNull(content) ? 20 : MAX(content.size.width, content.size.height);
        CGFloat d = inNav ? MAX(36, MIN(38, glyph + 12)) : MAX(34, MIN(36, glyph + 10));
        width = height = d;
    } else if (inNav) {
        CGFloat ch = CGRectIsNull(content) ? 20 : content.size.height;
        CGFloat cw = CGRectIsNull(content) ? box.size.width : content.size.width;
        height = MAX(36, MIN(38, ch + 14));
        width = MAX(height, MAX(cw + 20, box.size.width + 2));
    } else {
        CGFloat ch = CGRectIsNull(content) ? 18 : content.size.height;
        CGFloat cw = CGRectIsNull(content) ? box.size.width : content.size.width;
        height = MAX(32, MIN(36, MAX(ch + 12, box.size.height + 4)));
        width = MAX(height, MAX(cw + 18, box.size.width + 6));
    }
    return CGRectMake(center.x - width / 2, center.y - height / 2, width, height);
}

static void WGPExpandGlass(WGPRole role, CGRect *rect, CGFloat *radius) {
    if (role == WGPBar) {
        *radius = 0;
        return;
    }
    if (role == WGPButton || role == WGPBubble || role == WGPReply) {
        if (role == WGPButton) *radius = MIN(rect->size.width, rect->size.height) / 2;
        else if (role == WGPBubble) *radius = MIN(18.0, MIN(rect->size.width, rect->size.height) / 2.0);
        else *radius = MIN(12.0, MIN(rect->size.width, rect->size.height) / 2.0);
        return;
    }
    if (role == WGPSearch) {
        *rect = CGRectInset(*rect, -3.0, -3.0);
        *radius = MIN(rect->size.width, rect->size.height) / 2;
        return;
    }
    CGFloat dx = (role == WGPChat || role == WGPComment) ? 1 : 2;
    CGFloat dy = (role == WGPChat || role == WGPComment) ? 0 : 2;
    *rect = CGRectInset(*rect, -dx, -dy);
    CGFloat maxR = MIN(rect->size.width, rect->size.height) / 2;
    if (role == WGPChat || role == WGPComment) {
        *radius = MIN(MAX(*radius, 14), maxR);
    } else {
        *radius = MIN(MAX(*radius + 2, 14), maxR);
    }
}

static CGRect WGPAvoidOverlap(UIView *host, UIView *parent, CGRect frame, WGPRole role, BOOL isCircle) {
    if (!parent || role == WGPBar || role == WGPBubble || role == WGPReply || role == WGPMenu || role == WGPAnchored ||
        role == WGPScrollSheet || role == WGPPageSheet || role == WGPPanel) return frame;
    CGRect hostFrame = host.frame;
    CGFloat minHGap = (role == WGPButton) ? 6.0 : 5.0;
    CGFloat minVGap = 4.0;
    CGFloat leftLimit = frame.origin.x;
    CGFloat rightLimit = CGRectGetMaxX(frame);
    CGFloat topLimit = frame.origin.y;
    CGFloat bottomLimit = CGRectGetMaxY(frame);
    CGPoint center = CGPointMake(CGRectGetMidX(frame), CGRectGetMidY(frame));
    CGFloat circleHalf = frame.size.width / 2.0;

    for (UIView *sib in parent.subviews) {
        if (sib == host || sib.hidden || sib.alpha < 0.01 || [sib isKindOfClass:WGPPlatter.class]) continue;
        CGRect sf = sib.frame;
        if (CGRectIsEmpty(sf) || sf.size.width > parent.bounds.size.width * 0.96) continue;
        if (CGRectContainsRect(sf, hostFrame)) continue;

        CGFloat vOverlap = MIN(CGRectGetMaxY(frame), CGRectGetMaxY(sf)) - MAX(CGRectGetMinY(frame), CGRectGetMinY(sf));
        CGFloat hOverlap = MIN(CGRectGetMaxX(frame), CGRectGetMaxX(sf)) - MAX(CGRectGetMinX(frame), CGRectGetMinX(sf));

        if (vOverlap > MIN(frame.size.height, sf.size.height) * 0.35) {
            if (CGRectGetMidX(sf) >= CGRectGetMidX(hostFrame)) {
                CGFloat desiredRight = CGRectGetMinX(sf) - minHGap;
                if (role == WGPButton && !isCircle && [sib isKindOfClass:UIControl.class] &&
                    CGRectGetMinX(sf) - CGRectGetMaxX(hostFrame) < 12 &&
                    !objc_getAssociatedObject(sib, &kShift) &&
                    CGRectGetMaxX(sf) + 10 <= parent.bounds.size.width) {
                    CGFloat nudge = 6.0;
                    sf.origin.x += nudge;
                    sib.frame = sf;
                    objc_setAssociatedObject(sib, &kShift, @(nudge), OBJC_ASSOCIATION_RETAIN_NONATOMIC);
                    desiredRight = CGRectGetMinX(sf) - minHGap;
                }
                if (isCircle) {
                    CGFloat avail = desiredRight - center.x;
                    if (avail > 14) circleHalf = MIN(circleHalf, avail);
                } else if (rightLimit > desiredRight) {
                    rightLimit = MAX(CGRectGetMaxX(hostFrame), desiredRight);
                }
            } else {
                CGFloat desiredLeft = CGRectGetMaxX(sf) + minHGap;
                if (isCircle) {
                    CGFloat avail = center.x - desiredLeft;
                    if (avail > 14) circleHalf = MIN(circleHalf, avail);
                } else if (leftLimit < desiredLeft) {
                    leftLimit = MIN(CGRectGetMinX(hostFrame), desiredLeft);
                }
            }
        }
        if (hOverlap > MIN(frame.size.width, sf.size.width) * 0.25) {
            if (CGRectGetMidY(sf) < CGRectGetMidY(hostFrame)) {
                CGFloat desiredTop = CGRectGetMaxY(sf) + minVGap;
                if (isCircle) {
                    CGFloat avail = center.y - desiredTop;
                    if (avail > 14) circleHalf = MIN(circleHalf, avail);
                } else if (topLimit < desiredTop) {
                    topLimit = MIN(CGRectGetMinY(hostFrame), desiredTop);
                }
            } else if (CGRectGetMidY(sf) > CGRectGetMidY(hostFrame)) {
                CGFloat desiredBottom = CGRectGetMinY(sf) - minVGap;
                if (isCircle) {
                    CGFloat avail = desiredBottom - center.y;
                    if (avail > 14) circleHalf = MIN(circleHalf, avail);
                } else if (bottomLimit > desiredBottom) {
                    bottomLimit = MAX(CGRectGetMaxY(hostFrame), desiredBottom);
                }
            }
        }
    }

    if (isCircle) {
        if (parent.window) {
            CGRect winRect = [parent convertRect:CGRectMake(center.x - circleHalf, center.y - circleHalf, circleHalf * 2, circleHalf * 2) toView:parent.window];
            CGFloat winW = parent.window.bounds.size.width;
            if (CGRectGetMaxX(winRect) > winW - 4) {
                CGFloat avail = (winW - 4) - CGRectGetMidX(winRect);
                if (avail > 14) circleHalf = MIN(circleHalf, avail);
            }
            if (CGRectGetMinX(winRect) < 4) {
                CGFloat avail = CGRectGetMidX(winRect) - 4;
                if (avail > 14) circleHalf = MIN(circleHalf, avail);
            }
        }
        CGFloat d = MAX(32.0, floor(circleHalf * 2.0));
        return CGRectMake(center.x - d / 2.0, center.y - d / 2.0, d, d);
    }

    if (WGPInNavBar(host) && parent.bounds.size.height >= 36 && parent.bounds.size.height <= 56) {
        topLimit = MAX(topLimit, 3.0);
        bottomLimit = MIN(bottomLimit, parent.bounds.size.height - 3.0);
    }
    CGFloat w = MAX(24, rightLimit - leftLimit);
    CGFloat h = MAX(24, bottomLimit - topLimit);
    return CGRectMake(leftLimit, topLimit, w, h);
}

static BOOL WGPBubbleHasContent(UIView *v, int depth) {
    if (!v || depth <= 0) return NO;
    for (UIView *sub in v.subviews) {
        if (sub.hidden || sub.alpha < 0.01 || [sub isKindOfClass:WGPPlatter.class]) continue;
        if ([sub isKindOfClass:UILabel.class] || [sub isKindOfClass:UITextView.class] ||
            [sub isKindOfClass:UIControl.class]) return YES;
        NSString *n = NSStringFromClass(sub.class);
        if ([n containsString:@"RichText"] || [n containsString:@"TextView"] || [n containsString:@"Label"]) return YES;
        if (WGPBubbleHasContent(sub, depth - 1)) return YES;
    }
    return NO;
}

static BOOL WGPUpdateStyleArrayColor(NSArray *styles, UIColor *color) {
    if (![styles isKindOfClass:NSArray.class] || !styles.count || !color) return NO;
    static Class textStyleCls;
    static SEL getTextSel, setTextSel, getDrawSel, setDrawSel;
    static dispatch_once_t once;
    dispatch_once(&once, ^{
        textStyleCls = NSClassFromString(@"TextStyle");
        getTextSel = NSSelectorFromString(@"oTextColor");
        setTextSel = NSSelectorFromString(@"setOTextColor:");
        getDrawSel = NSSelectorFromString(@"oDrawColor");
        setDrawSel = NSSelectorFromString(@"setODrawColor:");
    });
    BOOL changed = NO;
    for (id st in styles) {
        if (textStyleCls && ![st isKindOfClass:textStyleCls]) continue;
        NSString *sn = NSStringFromClass([st class]);
        if ([sn containsString:@"Link"] || [sn containsString:@"Url"] || [sn containsString:@"Phone"] ||
            [sn containsString:@"Emoji"] || [sn containsString:@"Image"]) continue;
        if ([st respondsToSelector:setTextSel]) {
            UIColor *cur = [st respondsToSelector:getTextSel] ? ((id (*)(id,SEL))objc_msgSend)(st, getTextSel) : nil;
            if (!WGPEqual(cur, color)) {
                ((void (*)(id,SEL,id))objc_msgSend)(st, setTextSel, color);
                changed = YES;
            }
        }
        if ([st respondsToSelector:setDrawSel]) {
            UIColor *cur = [st respondsToSelector:getDrawSel] ? ((id (*)(id,SEL))objc_msgSend)(st, getDrawSel) : nil;
            if (!WGPEqual(cur, color)) {
                ((void (*)(id,SEL,id))objc_msgSend)(st, setDrawSel, color);
                changed = YES;
            }
        }
    }
    return changed;
}

static char kFlippedColor;
static void WGPFlipRichTextView(UIView *rv, UIColor *color) {
    if (!rv || !color) return;
    static SEL getOTextSel, setOTextSel, arrSel, truncSel, updSel;
    static dispatch_once_t once;
    dispatch_once(&once, ^{
        getOTextSel = NSSelectorFromString(@"oTextColor");
        setOTextSel = NSSelectorFromString(@"setOTextColor:");
        arrSel = NSSelectorFromString(@"arrStyles");
        truncSel = NSSelectorFromString(@"truncatedTrailingStyles");
        updSel = NSSelectorFromString(@"updateFrames");
    });
    UIColor *lastFlipped = objc_getAssociatedObject(rv, &kFlippedColor);
    UIColor *curOText = [rv respondsToSelector:getOTextSel] ? ((id (*)(id,SEL))objc_msgSend)(rv, getOTextSel) : nil;
    if (lastFlipped && WGPEqual(lastFlipped, color) && (!curOText || WGPEqual(curOText, color))) {
        return;
    }
    BOOL changed = NO;
    if ([rv respondsToSelector:setOTextSel]) {
        if (!WGPEqual(curOText, color)) {
            ((void (*)(id,SEL,id))objc_msgSend)(rv, setOTextSel, color);
            changed = YES;
        }
    }
    if ([rv isKindOfClass:UILabel.class]) {
        UILabel *lbl = (UILabel *)rv;
        if (!WGPEqual(lbl.textColor, color)) {
            lbl.textColor = color;
            changed = YES;
        }
    } else if ([rv respondsToSelector:@selector(setTextColor:)]) {
        ((void (*)(id,SEL,id))objc_msgSend)(rv, @selector(setTextColor:), color);
    }
    if ([rv respondsToSelector:arrSel]) {
        id styles = ((id (*)(id,SEL))objc_msgSend)(rv, arrSel);
        if (WGPUpdateStyleArrayColor(styles, color)) changed = YES;
    }
    if ([rv respondsToSelector:truncSel]) {
        id tstyles = ((id (*)(id,SEL))objc_msgSend)(rv, truncSel);
        if (WGPUpdateStyleArrayColor(tstyles, color)) changed = YES;
    }
    Ivar attIv = class_getInstanceVariable(rv.class, "_attString");
    if (attIv) {
        const char *enc = ivar_getTypeEncoding(attIv);
        if (enc && enc[0] == '@') {
            id att = object_getIvar(rv, attIv);
            if ([att isKindOfClass:NSMutableAttributedString.class] && [att length] > 0) {
                NSMutableAttributedString *mas = (NSMutableAttributedString *)att;
                NSRange full = NSMakeRange(0, mas.length);
                __block BOOL attChanged = NO;
                [mas enumerateAttributesInRange:full options:0 usingBlock:^(NSDictionary<NSAttributedStringKey,id> *attrs, NSRange range, BOOL *stop) {
                    if (attrs[NSLinkAttributeName]) return;
                    if (!WGPEqual(attrs[NSForegroundColorAttributeName], color)) {
                        [mas addAttribute:NSForegroundColorAttributeName value:color range:range];
                        attChanged = YES;
                    }
                }];
                if (attChanged) {
                    changed = YES;
                    if ([rv respondsToSelector:updSel]) ((void (*)(id,SEL))objc_msgSend)(rv, updSel);
                }
            }
        }
    }
    objc_setAssociatedObject(rv, &kFlippedColor, color, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    if (changed) {
        Ivar imgIv = class_getInstanceVariable(rv.class, "_oImage");
        if (imgIv) {
            const char *enc = ivar_getTypeEncoding(imgIv);
            if (enc && enc[0] == '@' && object_getIvar(rv, imgIv) != nil) {
                object_setIvar(rv, imgIv, nil);
            }
        }
        [rv setNeedsDisplay];
    }
}

static void WGPFlipBubbleText(UIView *node, UIColor *color, int depth, UIView *skip) {
    if (!node || !color || depth <= 0 || node == skip || node.hidden || [node isKindOfClass:WGPPlatter.class]) return;
    NSString *clsName = NSStringFromClass(node.class);
    if ([clsName containsString:@"RichTextView"]) {
        WGPFlipRichTextView(node, color);
        return;
    }
    if ([node isKindOfClass:UILabel.class]) {
        UILabel *lbl = (UILabel *)node;
        if (!WGPEqual(lbl.textColor, color)) lbl.textColor = color;
        return;
    }
    for (UIView *sub in node.subviews) WGPFlipBubbleText(sub, color, depth - 1, skip);
}

static void WGPFlipBubbleOwnerFast(UIView *owner, UIColor *color, UIView *reply) {
    UIView *rt = WGPIvarView(owner, "m_richTextView");
    UIView *tr = WGPIvarView(owner, "m_translateRichTextView");
    if (rt || tr) {
        if (rt && !rt.hidden) WGPFlipRichTextView(rt, color);
        if (tr && !tr.hidden) WGPFlipRichTextView(tr, color);
        return;
    }
    WGPFlipBubbleText(owner, color, 3, reply);
}

static BOOL WGPBoolMsg(id obj, SEL sel) {
    return (obj && sel && [obj respondsToSelector:sel]) ? ((BOOL (*)(id,SEL))objc_msgSend)(obj, sel) : NO;
}

static void WGPBubbleSegmentFlags(UIView *owner, BOOL *joinTop, BOOL *joinBottom) {
    *joinTop = NO;
    *joinBottom = NO;
    if (!owner) return;
    static SEL vmSel, splitSel, subsSel, parentSel, startHSel;
    static SEL firstSel, bFirstSel, midSel, bMidSel, lastSel, bLastSel;
    static Class subCls;
    static dispatch_once_t once;
    dispatch_once(&once, ^{
        vmSel = NSSelectorFromString(@"viewModel");
        splitSel = NSSelectorFromString(@"isLongSplitMessage");
        subsSel = NSSelectorFromString(@"subViewModels");
        parentSel = NSSelectorFromString(@"parentModel");
        startHSel = NSSelectorFromString(@"startHeight");
        firstSel = NSSelectorFromString(@"isFirstMessage");
        bFirstSel = NSSelectorFromString(@"b_isFirstMessage");
        midSel = NSSelectorFromString(@"isMiddleMessage");
        bMidSel = NSSelectorFromString(@"b_isMiddleMessage");
        lastSel = NSSelectorFromString(@"isLastMessage");
        bLastSel = NSSelectorFromString(@"b_isLastMessage");
        subCls = NSClassFromString(@"TextMessageSubViewModel");
    });
    id vm = [owner respondsToSelector:vmSel] ? ((id (*)(id,SEL))objc_msgSend)(owner, vmSel) : nil;
    if (!vm) {
        Ivar iv = class_getInstanceVariable(owner.class, "m_viewModel");
        if (iv) {
            const char *t = ivar_getTypeEncoding(iv);
            if (t && t[0] == '@') vm = object_getIvar(owner, iv);
        }
    }
    if (!vm) return;

    // 1. Check parentModel / subViewModels directly (reliable for WeChat 8.0.81 long split messages).
    id parent = [vm respondsToSelector:parentSel] ? ((id (*)(id,SEL))objc_msgSend)(vm, parentSel) : nil;
    if (!parent) {
        Ivar piv = class_getInstanceVariable([vm class], "_parentModel");
        if (piv) {
            const char *t = ivar_getTypeEncoding(piv);
            if (t && t[0] == '@') parent = object_getIvar(vm, piv);
        }
    }
    if (parent) {
        id subsObj = [parent respondsToSelector:subsSel] ? ((id (*)(id,SEL))objc_msgSend)(parent, subsSel) : nil;
        if (!subsObj) {
            Ivar siv = class_getInstanceVariable([parent class], "m_subViewModels");
            if (siv) {
                const char *t = ivar_getTypeEncoding(siv);
                if (t && t[0] == '@') subsObj = object_getIvar(parent, siv);
            }
        }
        if ([subsObj isKindOfClass:NSArray.class]) {
            NSArray *subs = (NSArray *)subsObj;
            NSUInteger cnt = subs.count;
            NSUInteger idx = [subs indexOfObjectIdenticalTo:vm];
            if (idx != NSNotFound && cnt > 0) {
                if (cnt == 1) {
                    *joinTop = YES;
                    return;
                }
                if (idx == 0) {
                    double sh = 0;
                    if ([vm respondsToSelector:startHSel]) {
                        sh = ((double (*)(id,SEL))objc_msgSend)(vm, startHSel);
                    }
                    *joinTop = (sh > 0.5);
                    *joinBottom = YES;
                    return;
                }
                if (idx + 1 < cnt) {
                    *joinTop = YES;
                    *joinBottom = YES;
                    return;
                }
                *joinTop = YES;
                return;
            }
        }
    }
    id ownSubsObj = [vm respondsToSelector:subsSel] ? ((id (*)(id,SEL))objc_msgSend)(vm, subsSel) : nil;
    if (!ownSubsObj) {
        Ivar siv = class_getInstanceVariable([vm class], "m_subViewModels");
        if (siv) {
            const char *t = ivar_getTypeEncoding(siv);
            if (t && t[0] == '@') ownSubsObj = object_getIvar(vm, siv);
        }
    }
    if ([ownSubsObj isKindOfClass:NSArray.class] && ((NSArray *)ownSubsObj).count > 1) {
        NSArray *subs = (NSArray *)ownSubsObj;
        NSUInteger cnt = subs.count;
        NSUInteger idx = [subs indexOfObjectIdenticalTo:vm];
        if (idx == NSNotFound || idx == 0) {
            *joinBottom = YES;
        } else if (idx + 1 < cnt) {
            *joinTop = YES;
            *joinBottom = YES;
        } else {
            *joinTop = YES;
        }
        return;
    }

    // 2. Fallback to b_isFirst/Middle/Last and isFirst/Middle/Last only for split models.
    BOOL isSub = (subCls && [vm isKindOfClass:subCls]);
    BOOL isSplit = isSub || WGPBoolMsg(vm, splitSel);
    if (!isSplit) return;
    BOOL isMid = WGPBoolMsg(vm, midSel) || WGPBoolMsg(vm, bMidSel);
    BOOL isFirst = WGPBoolMsg(vm, firstSel) || WGPBoolMsg(vm, bFirstSel);
    BOOL isLast = WGPBoolMsg(vm, lastSel) || WGPBoolMsg(vm, bLastSel);
    if (isMid) {
        *joinTop = YES;
        *joinBottom = YES;
    } else if (isFirst && !isLast) {
        *joinBottom = YES;
    } else if (isLast && !isFirst) {
        *joinTop = YES;
    }
}

static void WGPClearReplyTree(WGPBinding *b, UIView *node, UIView *root, int depth) {
    if (!node || depth <= 0 || [node isKindOfClass:WGPPlatter.class] || WGPExcluded(node)) return;
    if (node == root) {
        WGPClearSkin(b, node);
        [b lockSkinView:node];
        if ([node isKindOfClass:UIButton.class]) {
            UIButton *btn = (UIButton *)node;
            UIControlState states[] = {UIControlStateNormal, UIControlStateDisabled, UIControlStateHighlighted, UIControlStateSelected};
            for (size_t i = 0; i < sizeof(states) / sizeof(states[0]); i++) {
                UIImage *bgImg = [btn backgroundImageForState:states[i]];
                if (bgImg) {
                    if (!b.savedButtonBgImages) b.savedButtonBgImages = [NSMutableDictionary dictionary];
                    NSNumber *key = @(states[i]);
                    if (!b.savedButtonBgImages[key]) b.savedButtonBgImages[key] = bgImg;
                    [btn setBackgroundImage:nil forState:states[i]];
                }
            }
        }
    }
    CGSize rs = root.bounds.size;
    for (UIView *sub in node.subviews) {
        if (sub.hidden || [sub isKindOfClass:WGPPlatter.class] || [sub isKindOfClass:UILabel.class]) continue;
        NSString *sn = NSStringFromClass(sub.class);
        if ([sn containsString:@"RichTextView"]) continue;
        CGRect sr = [sub convertRect:sub.bounds toView:root];
        BOOL coversBg = rs.width > 0 && rs.height > 0 &&
            sr.size.width >= rs.width * 0.45 && sr.size.height >= rs.height * 0.45;
        BOOL namedBg = [sn containsString:@"Background"] || [sn containsString:@"Bg"] || [sn containsString:@"Backdrop"];
        if (coversBg || namedBg) {
            WGPClearSkin(b, sub);
            [b lockSkinView:sub];
            if ([sub isKindOfClass:UIButton.class]) {
                UIButton *sbtn = (UIButton *)sub;
                [sbtn setBackgroundImage:nil forState:UIControlStateNormal];
                [sbtn setBackgroundImage:nil forState:UIControlStateHighlighted];
            }
            if ([sub isKindOfClass:UIImageView.class]) {
                WGPClearImage(b, (UIImageView *)sub);
                if (!WGPBubbleHasContent(sub, 2)) WGPFadeLeaf(b, sub);
            } else if (!WGPBubbleHasContent(sub, 2) && !sub.subviews.count) {
                WGPFadeLeaf(b, sub);
            }
        }
        WGPClearReplyTree(b, sub, root, depth - 1);
    }
}

static void WGPHideBubbleLayer(WGPBinding *b, UIView *v) {
    if (!v || [v isKindOfClass:WGPPlatter.class]) return;
    WGPClearSkin(b, v);
    if ([v isKindOfClass:UIImageView.class]) {
        WGPClearImage(b, (UIImageView *)v);
    }
    if (!WGPBubbleHasContent(v, 3)) {
        WGPFadeLeaf(b, v);
    }
}

static void WGPPlainBase(WGPBinding *b, UIView *owner, WGPRole role) {
    UIView *host = b.host;
    WGPClearSkin(b, host);
    if (role == WGPBubble) {
        WGPHideBubbleLayer(b, host);
        const char *extraIvars[] = {"m_bgImageView", "_plainBgView", "m_maskImageView", "_bgBlurView"};
        for (size_t i = 0; i < sizeof(extraIvars) / sizeof(extraIvars[0]); i++) {
            UIView *extra = WGPIvarView(owner, extraIvars[i]);
            if (extra && extra != host) WGPHideBubbleLayer(b, extra);
        }
        UIView *plainProp = WGPChild(owner, @"plainBgView");
        if (plainProp && plainProp != host) WGPHideBubbleLayer(b, plainProp);
        return;
    }
    if (role == WGPReply) {
        WGPClearReplyTree(b, host, host, 5);
        return;
    }
    if ([host isKindOfClass:UIButton.class]) {
        UIButton *btn = (UIButton *)host;
        if (WGPButtonHasPlainBase(btn)) WGPClearButtonBase(b, btn);
        if (role == WGPButton || role == WGPChat) {
            UIControlState states[] = {UIControlStateNormal, UIControlStateDisabled, UIControlStateHighlighted, UIControlStateSelected};
            BOOL clearedAnyBg = NO;
            for (size_t i = 0; i < sizeof(states) / sizeof(states[0]); i++) {
                UIImage *bgImg = [btn backgroundImageForState:states[i]];
                if (bgImg) {
                    if (!b.savedButtonBgImages) b.savedButtonBgImages = [NSMutableDictionary dictionary];
                    NSNumber *key = @(states[i]);
                    if (!b.savedButtonBgImages[key]) b.savedButtonBgImages[key] = bgImg;
                    [btn setBackgroundImage:nil forState:states[i]];
                    clearedAnyBg = YES;
                }
            }
            if (role == WGPChat) [b lockSkinView:btn];
            if ((clearedAnyBg || [b.fills objectForKey:btn]) &&
                btn.traitCollection.userInterfaceStyle != UIUserInterfaceStyleDark) {
                WGPAdaptMenuNode(b, btn, YES, 2);
            }
        }
    }
    // Never mutate UITextField.background or borderStyle on iOS 17: switching the
    // internal provider to _UITextFieldNoBackgroundProvider crashes UISearchBar
    // with -[_UITextFieldNoBackgroundProvider backgroundView] unrecognized selector.
    if (role == WGPButton) {
        UIImageView *iconView = [host isKindOfClass:UIButton.class] ? ((UIButton *)host).imageView : nil;
        for (UIView *child in host.subviews) {
            if (child.hidden || [child isKindOfClass:UILabel.class] || [child isKindOfClass:UIControl.class] ||
                [child isKindOfClass:UIVisualEffectView.class] || [child isKindOfClass:WGPPlatter.class]) continue;
            NSString *n = NSStringFromClass(child.class);
            BOOL bgName = [n containsString:@"Background"] || [n containsString:@"Bg"] ||
                          [n containsString:@"Shadow"] || [n containsString:@"Backdrop"];
            if ([child isKindOfClass:UIImageView.class]) {
                // Only clear explicitly named background image views so custom icon buttons
                // (like chat dictation mic) never lose their foreground glyph.
                if (child != iconView && bgName && WGPFrameMatches(child, host)) {
                    WGPClearImage(b, (UIImageView *)child);
                    WGPClearSkin(b, child);
                    WGPFadeLeaf(b, child);
                    if (host.traitCollection.userInterfaceStyle != UIUserInterfaceStyleDark) {
                        WGPAdaptMenuNode(b, host, YES, 2);
                    }
                }
            } else if ((!child.subviews.count && WGPFrameMatches(child, host)) || bgName) {
                WGPClearSkin(b, child);
            }
        }
    }
    if (role == WGPBar) {
        for (UIView *child in host.subviews) {
            if (child.hidden || child.subviews.count || !WGPFrameMatches(child, host)) continue;
            if ([NSStringFromClass(child.class) isEqualToString:@"_UIBarBackgroundImageView"]) {
                WGPFadeLeaf(b, child);
            }
        }
    }
    if (role == WGPMenu || role == WGPAnchored) {
        UIView *arrow = WGPChild(owner, @"arrowImageView");
        if (arrow) WGPFadeLeaf(b, arrow);
        UIView *menuBg = WGPIvarView(owner, "m_viewBg");
        if (menuBg) {
            WGPClearSkin(b, menuBg);
            if ([menuBg isKindOfClass:UIImageView.class]) WGPClearImage(b, (UIImageView *)menuBg);
            if (menuBg.layer.shadowOpacity > 0) menuBg.layer.shadowOpacity = 0;
            // Never set m_viewBg.alpha = 0 when it encloses m_viewContent (host),
            // otherwise the entire + dropdown menu vanishes right after opening!
            if (![host isDescendantOfView:menuBg]) {
                WGPFadeLeaf(b, menuBg);
            } else {
                for (UIView *sub in menuBg.subviews) {
                    if (sub == host || [host isDescendantOfView:sub] || [sub isKindOfClass:WGPPlatter.class]) continue;
                    if ([sub isKindOfClass:UIImageView.class]) {
                        WGPClearImage(b, (UIImageView *)sub);
                        WGPClearSkin(b, sub);
                        WGPFadeLeaf(b, sub);
                    }
                }
            }
        }
        if (host.layer.shadowOpacity > 0) host.layer.shadowOpacity = 0;
        UIView *opBkg = WGPIvarView(owner, "m_bkgImageView");
        if (opBkg) {
            WGPClearSkin(b, opBkg);
            if ([opBkg isKindOfClass:UIImageView.class]) WGPClearImage(b, (UIImageView *)opBkg);
            WGPFadeLeaf(b, opBkg);
        }
        for (UIView *child in host.subviews) {
            if (child.hidden || [child isKindOfClass:UIControl.class] || [child isKindOfClass:UILabel.class] ||
                [child isKindOfClass:WGPPlatter.class]) continue;
            if ([child isKindOfClass:UIImageView.class] && WGPFrameMatches(child, host)) {
                WGPClearImage(b, (UIImageView *)child);
                WGPClearSkin(b, child);
                WGPFadeLeaf(b, child);
            } else if (!child.subviews.count && WGPFrameMatches(child, host)) {
                WGPClearSkin(b, child);
            }
        }
        BOOL lightMode = host.traitCollection.userInterfaceStyle != UIUserInterfaceStyleDark;
        WGPAdaptMenuNode(b, host, lightMode, 5);
    }
    if (role == WGPChat || role == WGPComment) {
        UIView *growBg = WGPIvarView(host, "_backgroundView");
        if (growBg) {
            WGPClearSkin(b, growBg);
            [b lockSkinView:growBg];
            if ([growBg isKindOfClass:UIImageView.class]) WGPClearImage(b, (UIImageView *)growBg);
            if (!growBg.subviews.count) WGPFadeLeaf(b, growBg);
        }
        UIView *innerTv = WGPIvarView(host, "_textView");
        if (innerTv) {
            WGPClearSkin(b, innerTv);
            [b lockSkinView:innerTv];
        }
        UIView *back = WGPBackingView(host);
        if (back) {
            WGPClearSkin(b, back);
            [b lockSkinView:back];
            if ([back isKindOfClass:UIImageView.class]) WGPClearImage(b, (UIImageView *)back);
            WGPFadeLeaf(b, back);
        }
        // Clear the white gradient fade behind MMGrowTextView's dictation mic without hiding the mic.
        SEL maskSel = NSSelectorFromString(@"setDictationIconMaskColor:");
        if ([host respondsToSelector:maskSel]) {
            ((void (*)(id,SEL,id))objc_msgSend)(host, maskSel, UIColor.clearColor);
        }
        UIView *inputBg = WGPChild(owner, @"inputBackgroundImageView");
        if (inputBg && WGPCoversField(inputBg, host)) {
            WGPClearSkin(b, inputBg);
            if ([inputBg isKindOfClass:UIImageView.class]) WGPClearImage(b, (UIImageView *)inputBg);
            WGPFadeLeaf(b, inputBg);
        }
        WGPClearSubtreeSkins(b, host, host, 3);
        // Clear compact card/wrapper gray background behind MMGrowTextView (e.g. remark/memo fields).
        UIView *anc = host.superview;
        for (int up = 0; up < 2 && anc && anc != owner && ![anc isKindOfClass:UIScrollView.class] &&
             ![anc isKindOfClass:UITableViewCell.class] && ![anc isKindOfClass:UIWindow.class]; up++, anc = anc.superview) {
            CGSize as = anc.bounds.size, hs = host.bounds.size;
            if (as.height < 180 && as.height <= hs.height + 28 && as.width <= hs.width + 56) {
                WGPClearSkin(b, anc);
                for (UIView *sib in anc.subviews) {
                    if (sib == host || [host isDescendantOfView:sib] || [sib isKindOfClass:UIControl.class] ||
                        [sib isKindOfClass:UILabel.class] || [sib isKindOfClass:WGPPlatter.class]) continue;
                    if ([sib isKindOfClass:UIImageView.class] && WGPCoversField(sib, host)) {
                        WGPClearImage(b, (UIImageView *)sib);
                        WGPClearSkin(b, sib);
                        WGPFadeLeaf(b, sib);
                    } else if (!sib.subviews.count && WGPCoversField(sib, host)) {
                        WGPClearSkin(b, sib);
                    }
                }
            }
        }
    }
    if (role == WGPSearch) {
        // Clear owner (bar itself), _searchBox, _searchBoxContainer, backgroundImageView and ancestors.
        // Never call setBarTintColor:/setTextFieldColor: inside layoutSubviews as they trigger
        // recursive setNeedsLayout loops that can freeze launch.
        WGPClearSkin(b, owner);
        UIView *webBg = WGPChild(owner, @"backgroundImageView");
        if (webBg && webBg != host && ![host isDescendantOfView:webBg]) {
            WGPClearSkin(b, webBg);
            if ([webBg isKindOfClass:UIImageView.class]) WGPClearImage(b, (UIImageView *)webBg);
            if (!webBg.subviews.count) WGPFadeLeaf(b, webBg);
        }
        UIView *boxContainer = WGPIvarView(owner, "_searchBoxContainer");
        if (boxContainer) WGPClearSkin(b, boxContainer);
        UIView *searchBox = WGPIvarView(owner, "_searchBox");
        if (searchBox) WGPClearSkin(b, searchBox);
        UIView *rootStack = WGPIvarView(owner, "_rootStackView");
        if (rootStack) WGPClearSkin(b, rootStack);
        for (UIView *p = host.superview; p && p != owner; p = p.superview) {
            WGPClearSkin(b, p);
            if (p.clipsToBounds) p.clipsToBounds = NO;
            [b lockSkinView:p];
        }
        if (host != owner) {
            if (host.clipsToBounds) host.clipsToBounds = NO;
            [b lockSkinView:host];
        }
        UIView *innerTf = [host isKindOfClass:UITextField.class] ? host : WGPFieldDescendant(host, UITextField.class, 4);
        if (innerTf) {
            WGPClearSkin(b, innerTf);
            WGPClearSearchBgTree(b, innerTf, innerTf, 4);
        }
        WGPClearSubtreeSkins(b, host, host, 3);
        if (![owner isKindOfClass:UISearchBar.class] && ![owner isKindOfClass:UITextField.class]) {
            WGPClearSubtreeSkins(b, owner, host, 4);
            // When home WCSearchBar overlays a sibling UISearchBarTextField container (430x49),
            // clear the underlying UISearchBarBackground and _UITextFieldImageBackgroundView
            // so its solid 414x34 white plate never bleeds behind WCSearchBar's GlassPlatter.
            UIView *barWrap = owner.superview;
            if (WGPIs(owner, @"WCSearchBar") && barWrap &&
                ![barWrap isKindOfClass:UIWindow.class] && ![barWrap isKindOfClass:UIScrollView.class] &&
                barWrap.bounds.size.height <= 72 && barWrap.subviews.count <= 12) {
                for (UIView *sib in barWrap.subviews) {
                    if (sib == owner || [sib isKindOfClass:WGPPlatter.class]) continue;
                    NSString *sn = NSStringFromClass(sib.class);
                    if ([sn containsString:@"SearchBarBackground"]) {
                        WGPClearSkin(b, sib);
                        WGPFadeLeaf(b, sib);
                    } else if ([sn containsString:@"SearchContainer"] || [sib isKindOfClass:UISearchBar.class]) {
                        WGPClearSkin(b, sib);
                        UIView *underTf = WGPFieldDescendant(sib, UITextField.class, 4);
                        if (underTf) {
                            WGPClearSkin(b, underTf);
                            WGPClearSearchBgTree(b, underTf, underTf, 4);
                        }
                    }
                }
            }
        }
        UIView *p = host;
        for (int up = 0; up < 3 && p; up++, p = p.superview) {
            UIView *sup = p.superview;
            if (!sup || [sup isKindOfClass:UIWindow.class] || [sup isKindOfClass:UIScrollView.class] ||
                [sup isKindOfClass:UITableViewCell.class] || sup.subviews.count > 80) break;
            if ([owner isKindOfClass:UITextField.class] && [sup isKindOfClass:UISearchBar.class]) {
                WGPClearSkin(b, sup);
            }
            for (UIView *cand in sup.subviews) {
                if (cand == host || cand == p || [host isDescendantOfView:cand] ||
                    [cand isKindOfClass:UIControl.class] || [cand isKindOfClass:UIVisualEffectView.class] ||
                    [cand isKindOfClass:WGPPlatter.class] || !WGPCoversField(cand, host)) continue;
                NSString *n = NSStringFromClass(cand.class);
                if ([n containsString:@"SearchFieldBackground"] || [n containsString:@"SearchBackground"] ||
                    [n containsString:@"SearchBarBackground"] || [n containsString:@"Background"] ||
                    (!cand.subviews.count && [cand isKindOfClass:UIImageView.class])) {
                    WGPClearSkin(b, cand);
                    if ([cand isKindOfClass:UIImageView.class]) WGPClearImage(b, (UIImageView *)cand);
                    if (!cand.subviews.count || [n containsString:@"SearchBarBackground"] || [n containsString:@"SearchFieldBackground"]) {
                        WGPFadeLeaf(b, cand);
                    }
                }
            }
            if (p == owner && ![owner isKindOfClass:UITextField.class]) break;
        }
    }
}

static WGPPlatter *WGPCreatePlatter(CGRect frame, UIView *owner, BOOL sibling) {
    WGPPlatter *p = [[WGPPlatter alloc] initWithFrame:frame];
    p.owner = owner;
    p.accessibilityIdentifier = @"com.ning.wechatglassplatter.single";
    p.autoresizingMask = sibling ? UIViewAutoresizingNone :
        (UIViewAutoresizingFlexibleWidth | UIViewAutoresizingFlexibleHeight);
    return p;
}

static void WGPPin(UIView *owner, WGPBinding *b, WGPRole role) {
    UIView *host = b.host;
    UIView *parent = host.superview;
    BOOL inlineSearchBar = (role == WGPSearch && ([owner isKindOfClass:UISearchBar.class] ||
                                                  [owner isKindOfClass:UITextField.class] ||
                                                  [parent isKindOfClass:UIStackView.class]));
    BOOL sibling = role != WGPBar && !inlineSearchBar && parent && ![parent isKindOfClass:UIWindow.class];
    UIView *container = sibling ? parent : host;
    if (role == WGPSearch) {
        if (host.clipsToBounds) host.clipsToBounds = NO;
        UIView *clipAnc = parent;
        for (int up = 0; up < 5 && clipAnc && ![clipAnc isKindOfClass:UIWindow.class] &&
             ![clipAnc isKindOfClass:UIScrollView.class] && ![clipAnc isKindOfClass:UITableViewCell.class];
             up++, clipAnc = clipAnc.superview) {
            if (clipAnc.clipsToBounds) clipAnc.clipsToBounds = NO;
            if (clipAnc == owner && !WGPIs(owner, @"WCSearchBar")) break;
        }
    }
    BOOL isCircle = NO;
    CGRect rect = role == WGPButton ? WGPButtonFrame(host, &isCircle) : host.bounds;
    WGPPlatter *p = b.platter;
    if (CGRectIsNull(rect) || CGRectIsEmpty(rect)) {
        if (p) p.hidden = YES;
        return;
    }
    CGFloat radius = host.layer.cornerRadius;
    WGPExpandGlass(role, &rect, &radius);
    CGRect frame = sibling ? [host convertRect:rect toView:parent] : rect;
    if (role == WGPBubble && frame.size.width > 46 && owner.bounds.size.width > 120) {
        CGRect inCell = [parent convertRect:frame toView:owner];
        if (CGRectGetMidX(inCell) > owner.bounds.size.width * 0.5) {
            frame.size.width -= 5.0;
        } else {
            frame.origin.x += 5.0;
            frame.size.width -= 5.0;
        }
    }
    if (inlineSearchBar) {
        radius = MIN(frame.size.width, frame.size.height) / 2;
    }
    if (role == WGPButton && WGPInNavBar(host) && parent.window) {
        UIView *navBar = WGPAncestor(host, @"UINavigationBar") ?: WGPAncestor(host, @"WCCustomNavigationBar");
        if (navBar && (navBar.hidden || navBar.alpha < 0.05)) {
            if (p) p.hidden = YES;
            return;
        }
    }
    if (role == WGPButton && !WGPInNavBar(host) && parent.window) {
        CGRect wf = [parent convertRect:frame toView:parent.window];
        if (CGRectGetMinX(wf) < -4 || CGRectGetMaxX(wf) > parent.window.bounds.size.width + 4) {
            if (p) p.hidden = YES;
            return;
        }
    }
    // Never bleed outside a clipping menu container (e.g. WCOperateFloatView).
    if (sibling && parent.clipsToBounds && (role == WGPMenu || role == WGPAnchored)) {
        frame = CGRectIntersection(frame, CGRectInset(parent.bounds, 1, 1));
        radius = MIN(radius, MIN(frame.size.width, frame.size.height) / 2);
    }
    if (sibling) {
        frame = WGPAvoidOverlap(host, parent, frame, role, isCircle);
        if (role == WGPButton || role == WGPSearch) {
            radius = MIN(frame.size.width, frame.size.height) / 2;
        } else {
            radius = MIN(radius, MIN(frame.size.width, frame.size.height) / 2);
        }
    }
    if (!p) {
        b.platter = p = WGPCreatePlatter(frame, owner, sibling);
    }
    UIUserInterfaceStyle style = host.traitCollection.userInterfaceStyle;
    BOOL lightGlass = (role == WGPBubble || role == WGPReply);
    if (lightGlass) {
        if (p.body) p.body.hidden = YES;
        p.style = style;
    } else {
        [p ensureBody];
        if (!p.body.effect || p.style != style || !WGPEqual(p.body.effect, b.applied)) {
            p.body.effect = [WGPGlass materialForView:host];
            p.style = style;
            b.applied = (UIBlurEffect *)p.body.effect;
        }
        if (!p.body.effect) return;
        p.body.hidden = NO;
    }
    BOOL joinTop = NO, joinBottom = NO;
    if (role == WGPBubble) {
        WGPBubbleSegmentFlags(owner, &joinTop, &joinBottom);
        if (joinTop && frame.origin.y > 0 && frame.origin.y <= 16.0) {
            frame.size.height += frame.origin.y;
            frame.origin.y = 0;
        }
        if (joinBottom && parent) {
            CGFloat maxH = parent.bounds.size.height - frame.origin.y;
            if (maxH > frame.size.height && (maxH - frame.size.height) <= 16.0) {
                frame.size.height = maxH;
            }
        }
    }
    if (lightGlass) {
        if (role == WGPBubble && parent && parent.clipsToBounds &&
            ![parent isKindOfClass:UITableViewCell.class] && ![parent isKindOfClass:UIScrollView.class] &&
            ![parent isKindOfClass:UIWindow.class]) {
            parent.clipsToBounds = NO;
        }
        p.backgroundColor = (style == UIUserInterfaceStyleDark)
            ? [UIColor colorWithWhite:1.0 alpha:0.12]
            : [UIColor colorWithWhite:1.0 alpha:0.34];
        p.layer.cornerCurve = kCACornerCurveContinuous;
        p.layer.borderWidth = 0;
        if (p.rimLayer) p.rimLayer.hidden = YES;
        if (joinTop || joinBottom) {
            p.clipsToBounds = YES;
            CACornerMask mask = 0;
            if (!joinTop) mask |= (kCALayerMinXMinYCorner | kCALayerMaxXMinYCorner);
            if (!joinBottom) mask |= (kCALayerMinXMaxYCorner | kCALayerMaxXMaxYCorner);
            p.layer.maskedCorners = mask;
            p.layer.cornerRadius = (joinTop && joinBottom) ? 0 : radius;
        } else {
            p.clipsToBounds = NO;
            p.layer.maskedCorners = kCALayerMinXMinYCorner | kCALayerMaxXMinYCorner |
                                    kCALayerMinXMaxYCorner | kCALayerMaxXMaxYCorner;
            p.layer.cornerRadius = radius;
        }
    } else {
        p.clipsToBounds = NO;
        p.backgroundColor = UIColor.clearColor;
        p.layer.cornerRadius = 0;
        p.layer.borderWidth = 0;
        if (p.rimLayer) p.rimLayer.hidden = YES;
    }
    if (!CGRectEqualToRect(p.frame, frame)) p.frame = frame;
    if (!lightGlass && p.body) {
        if (!CGRectEqualToRect(p.body.frame, p.bounds)) p.body.frame = p.bounds;
        if (p.body.layer.cornerRadius != radius) p.body.layer.cornerRadius = radius;
    }
    if (sibling) {
        if (lightGlass) {
            NSMutableArray *stale = nil;
            for (UIView *sub in parent.subviews) {
                if (sub != p && [sub isKindOfClass:WGPPlatter.class] && ((WGPPlatter *)sub).owner == owner) {
                    if (!stale) stale = [NSMutableArray new];
                    [stale addObject:sub];
                }
            }
            for (UIView *sub in stale) [sub removeFromSuperview];
        }
        NSUInteger hostIdx = [parent.subviews indexOfObjectIdenticalTo:host];
        if (hostIdx == NSNotFound) return;
        if (p.superview != parent) {
            [parent insertSubview:p belowSubview:host];
        } else {
            NSUInteger curIdx = [parent.subviews indexOfObjectIdenticalTo:p];
            if (curIdx > hostIdx) [parent insertSubview:p belowSubview:host];
        }
    } else {
        if (p.superview != container) [container insertSubview:p atIndex:0];
        else if (container.subviews.firstObject != p) [container sendSubviewToBack:p];
    }
    if (p.hidden) p.hidden = NO;
    CGFloat targetAlpha = (role == WGPBubble) ? owner.alpha : host.alpha;
    if (p.alpha != targetAlpha) p.alpha = targetAlpha;
    if (!b.nativeCleared && b.nativeHost && b.slot != WGPOwned) WGPDisableNative(b);
    if (role != WGPButton && role != WGPBubble && role != WGPReply && role != WGPSearch && role != WGPChat && role != WGPComment) {
        WGPPlainBase(b, owner, role);
    } else if (!b.fills && !b.images && !b.faded && !b.clearedConfigBackground && !b.savedButtonBgImages) {
        WGPPlainBase(b, owner, role);
    }
    if (role == WGPBubble) {
        UIView *reply = WGPIvarView(owner, "m_msgReplyView") ?: WGPChild(owner, @"getReferView");
        UIColor *txtColor = (style == UIUserInterfaceStyleDark)
            ? [UIColor colorWithWhite:1.0 alpha:0.94]
            : [UIColor colorWithWhite:0.08 alpha:1.0];
        WGPFlipBubbleOwnerFast(owner, txtColor, reply);
        if (reply && !reply.hidden && reply.alpha > 0.05 && WGPGeometry(reply)) {
            CGRect replyRect = [reply convertRect:reply.bounds toView:parent];
            CGRect inter = CGRectIntersection(replyRect, frame);
            CGFloat replyArea = replyRect.size.width * replyRect.size.height;
            CGFloat interArea = CGRectIsNull(inter) ? 0.0 : (inter.size.width * inter.size.height);
            BOOL overlapsBubble = (replyArea > 0 && interArea >= replyArea * 0.45);
            if (overlapsBubble) {
                WGPBinding *rb = objc_getAssociatedObject(reply, &kBinding);
                if (rb) WGPRelease(reply, rb);
                WGPClearReplyTree(b, reply, reply, 3);
                UIColor *replyColor = (style == UIUserInterfaceStyleDark)
                    ? [UIColor colorWithWhite:1.0 alpha:0.86]
                    : [UIColor colorWithWhite:0.20 alpha:1.0];
                WGPFlipBubbleText(reply, replyColor, 4, nil);
            } else {
                WGPRefresh(reply, WGPReply);
            }
        }
    } else if (role == WGPReply) {
        UIColor *replyColor = (style == UIUserInterfaceStyleDark)
            ? [UIColor colorWithWhite:1.0 alpha:0.84]
            : [UIColor colorWithWhite:0.25 alpha:1.0];
        WGPFlipBubbleText(host, replyColor, 4, nil);
    }
    if (lightGlass) {
        CGRect drawRect = p.bounds;
        BOOL segmented = (joinTop || joinBottom);
        if (segmented) {
            CGFloat topPad = joinTop ? 24.0 : 0.0;
            CGFloat botPad = joinBottom ? 24.0 : 0.0;
            drawRect = CGRectMake(0, -topPad, p.bounds.size.width, p.bounds.size.height + topPad + botPad);
        }
        [b.glass drawBubbleOn:p rect:drawRect radius:radius shadow:!segmented];
    } else {
        [b.glass drawOn:p rect:p.bounds radius:radius shadow:YES];
    }
}

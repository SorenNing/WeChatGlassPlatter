// Included by WeChatGlassPlatter.m after carrier helpers and WGPFrameMatches.
// Never resize a native control or alter its tap target; mount an expanded
// sibling platter behind the host and clear native gray backgrounds reversibly.

static UIView *WGPAncestor(UIView *v, NSString *name) {
    Class cls = NSClassFromString(name);
    if (!cls) return nil;
    for (UIView *p = v.superview; p; p = p.superview) {
        if ([p isKindOfClass:cls]) return p;
    }
    return nil;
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

static UIView *WGPSearchRoot(UIView *bar) {
    if ([bar isKindOfClass:UISearchBar.class]) {
        UIView *f = WGPChild(bar, @"getTextField");
        if (![f isKindOfClass:UITextField.class]) f = WGPChild(bar, @"searchTextField");
        if (![f isKindOfClass:UITextField.class]) f = WGPFieldDescendant(bar, UITextField.class, 5);
        return WGPFieldSize(f, bar, YES) ? f : nil;
    }
    for (NSString *key in @[@"searchBox", @"searchBoxContainer", @"textField", @"textView"]) {
        UIView *box = WGPChild(bar, key);
        if (!WGPFieldSize(box, bar, YES)) continue;
        BOOL wholeRow = box.bounds.size.width >= bar.bounds.size.width - 2 &&
                        bar.window && box.bounds.size.width >= bar.window.bounds.size.width - 2;
        if (wholeRow && ![box isKindOfClass:UITextField.class]) continue;
        return box;
    }
    UIView *tf = WGPFieldDescendant(bar, UITextField.class, 5);
    return WGPFieldSize(tf, bar, YES) ? tf : nil;
}

static UIView *WGPBackingView(UIView *grow) {
    if (!WGPIs(grow, @"MMGrowTextView")) return nil;
    Ivar iv = class_getInstanceVariable(NSClassFromString(@"MMGrowTextView"), "_backgroundView");
    const char *t = iv ? ivar_getTypeEncoding(iv) : NULL;
    id value = (t && t[0] == '@') ? object_getIvar(grow, iv) : nil;
    return [value isKindOfClass:UIView.class] && value != grow && [value isDescendantOfView:grow] ? value : nil;
}

static BOOL WGPCoversField(UIView *item, UIView *field) {
    if (!item || !field || item.window != field.window || item.hidden) return NO;
    CGRect r = [item convertRect:item.bounds toView:field], f = field.bounds;
    return r.size.width >= f.size.width * 0.72 && r.size.width <= f.size.width + 24 &&
           r.size.height >= f.size.height * 0.55 && r.size.height <= f.size.height + 24 &&
           fabs(CGRectGetMidX(r) - CGRectGetMidX(f)) <= 14 &&
           fabs(CGRectGetMidY(r) - CGRectGetMidY(f)) <= 12;
}

static void WGPClearSkin(WGPBinding *b, UIView *v) {
    if (!v || [v isKindOfClass:UIVisualEffectView.class] || [v isKindOfClass:WGPPlatter.class] || WGPExcluded(v)) return;
    UIColor *fill = v.backgroundColor;
    if (fill && CGColorGetAlpha([fill resolvedColorWithTraitCollection:v.traitCollection].CGColor) > 0.001) {
        if (!b.fills) b.fills = [NSMapTable weakToStrongObjectsMapTable];
        if (![b.fills objectForKey:v]) [b.fills setObject:fill forKey:v];
        v.backgroundColor = UIColor.clearColor;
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
}

static CGRect WGPContentRect(UIView *root, UIView *host, CGRect current, NSUInteger depth) {
    if (!depth || root.hidden || [root isKindOfClass:WGPPlatter.class]) return current;
    if ([root isKindOfClass:UILabel.class] && ((UILabel *)root).text.length) {
        CGRect r = [root convertRect:root.bounds toView:host];
        if (!CGRectIsEmpty(r)) current = CGRectIsNull(current) ? r : CGRectUnion(current, r);
    } else if ([root isKindOfClass:UIImageView.class] && ((UIImageView *)root).image) {
        CGRect r = [root convertRect:root.bounds toView:host];
        if (!CGRectIsEmpty(r) && r.size.width <= host.bounds.size.width + 2 &&
            r.size.height <= host.bounds.size.height + 2) {
            current = CGRectIsNull(current) ? r : CGRectUnion(current, r);
        }
    }
    if ([root isKindOfClass:UIControl.class] && root != host) return current;
    if (root.subviews.count > 40) return current;
    for (UIView *v in root.subviews) current = WGPContentRect(v, host, current, depth - 1);
    return current;
}

static CGRect WGPButtonFrame(UIView *host) {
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
        if (content.size.height <= 48) image = YES;
    }
    if (!title && !image && !WGPIs(host, @"CameraScanBlurButtonWrapView") &&
        !WGPIs(host, @"_UIButtonBarButton")) return CGRectNull;

    BOOL compact = box.size.height <= 64 && box.size.width <= 180;
    if (!compact) return CGRectInset(box, -6, -5);

    CGPoint center = CGRectIsNull(content) ? CGPointMake(CGRectGetMidX(box), CGRectGetMidY(box)) :
        CGPointMake(CGRectGetMidX(content), CGRectGetMidY(content));
    CGFloat width, height;
    if (!title) {
        CGFloat glyph = CGRectIsNull(content) ? MIN(box.size.width, box.size.height) :
            MAX(content.size.width, content.size.height);
        CGFloat d = MAX(46, MIN(52, MAX(glyph + 20, MIN(box.size.width, box.size.height) + 6)));
        width = height = d;
    } else {
        CGFloat ch = CGRectIsNull(content) ? 22 : content.size.height;
        CGFloat cw = CGRectIsNull(content) ? box.size.width : content.size.width;
        height = MAX(46, MIN(54, MAX(ch + 18, box.size.height + 6)));
        width = MAX(height, MAX(cw + 28, box.size.width + 12));
    }
    return CGRectMake(center.x - width / 2, center.y - height / 2, width, height);
}

static void WGPExpandGlass(WGPRole role, CGRect *rect, CGFloat *radius) {
    if (role == WGPBar) {
        *radius = 0;
        return;
    }
    if (role == WGPButton) {
        *radius = MIN(rect->size.width, rect->size.height) / 2;
        return;
    }
    CGFloat dx = 8, dy = 7;
    if (role == WGPSearch || role == WGPChat || role == WGPComment) {
        dx = 8; dy = 6;
    }
    *rect = CGRectInset(*rect, -dx, -dy);
    CGFloat maxR = MIN(rect->size.width, rect->size.height) / 2;
    if (role == WGPSearch) {
        *radius = maxR;
    } else if (role == WGPChat || role == WGPComment) {
        *radius = MIN(MAX(*radius + 6, 20), maxR);
    } else {
        *radius = MIN(MAX(*radius + 6, 22), maxR);
    }
}

static void WGPPlainBase(WGPBinding *b, UIView *owner, WGPRole role) {
    UIView *host = b.host;
    WGPClearSkin(b, host);
    if ([host isKindOfClass:UIButton.class] && WGPButtonHasPlainBase((UIButton *)host)) {
        WGPClearButtonBase(b, (UIButton *)host);
    }
    if (role == WGPButton) {
        UIImageView *iconView = [host isKindOfClass:UIButton.class] ? ((UIButton *)host).imageView : nil;
        for (UIView *child in host.subviews) {
            if (child.hidden || [child isKindOfClass:UILabel.class] || [child isKindOfClass:UIControl.class] ||
                [child isKindOfClass:UIVisualEffectView.class] || [child isKindOfClass:WGPPlatter.class]) continue;
            NSString *n = NSStringFromClass(child.class);
            BOOL bgName = [n containsString:@"Background"] || [n containsString:@"Bg"] ||
                          [n containsString:@"Shadow"] || [n containsString:@"Backdrop"];
            if ([child isKindOfClass:UIImageView.class]) {
                if (child != iconView && bgName && WGPFrameMatches(child, host)) {
                    WGPClearImage(b, (UIImageView *)child);
                    WGPClearSkin(b, child);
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
    if (role == WGPChat || role == WGPComment) {
        UIView *back = WGPBackingView(host);
        if (back) {
            WGPClearSkin(b, back);
            if ([back isKindOfClass:UIImageView.class]) WGPClearImage(b, (UIImageView *)back);
        }
        UIView *inputBg = WGPChild(owner, @"inputBackgroundImageView");
        if (inputBg && WGPCoversField(inputBg, host)) {
            WGPClearSkin(b, inputBg);
            if ([inputBg isKindOfClass:UIImageView.class]) WGPClearImage(b, (UIImageView *)inputBg);
        }
        UIView *tv = [host isKindOfClass:UITextView.class] ? host : WGPFieldDescendant(host, UITextView.class, 3);
        if (tv) WGPClearSkin(b, tv);
    }
    if (role == WGPSearch) {
        for (UIView *child in host.subviews) {
            if (child.hidden || [child isKindOfClass:UILabel.class] || [child isKindOfClass:UIControl.class] ||
                [child isKindOfClass:WGPPlatter.class]) continue;
            NSString *n = NSStringFromClass(child.class);
            BOOL bgName = [n containsString:@"SearchFieldBackground"] || [n containsString:@"SearchBackground"] ||
                          [n containsString:@"SearchBarBackground"];
            if (bgName || (!child.subviews.count && WGPFrameMatches(child, host))) {
                WGPClearSkin(b, child);
                if ([child isKindOfClass:UIImageView.class]) WGPClearImage(b, (UIImageView *)child);
                if (!child.subviews.count) WGPFadeLeaf(b, child);
            }
        }
        for (UIView *p = host; p && p != owner; p = p.superview) {
            UIView *sup = p.superview;
            if (!sup || sup.subviews.count > 80) break;
            for (UIView *cand in sup.subviews) {
                if (cand == host || cand == p || [cand isKindOfClass:UIControl.class] ||
                    [cand isKindOfClass:UIVisualEffectView.class] || [cand isKindOfClass:WGPPlatter.class] ||
                    !WGPCoversField(cand, host)) continue;
                NSString *n = NSStringFromClass(cand.class);
                if ([n containsString:@"SearchFieldBackground"] || [n containsString:@"SearchBackground"] ||
                    [n containsString:@"SearchBarBackground"]) {
                    WGPClearSkin(b, cand);
                    if ([cand isKindOfClass:UIImageView.class]) WGPClearImage(b, (UIImageView *)cand);
                    if (!cand.subviews.count) WGPFadeLeaf(b, cand);
                }
            }
        }
    }
}

static void WGPPin(UIView *owner, WGPBinding *b, WGPRole role) {
    UIView *host = b.host;
    UIView *parent = host.superview;
    BOOL sibling = role != WGPBar && parent && ![parent isKindOfClass:UIWindow.class];
    UIView *container = sibling ? parent : host;
    CGRect rect = role == WGPButton ? WGPButtonFrame(host) : host.bounds;
    WGPPlatter *p = b.platter;
    if (CGRectIsNull(rect) || CGRectIsEmpty(rect)) return;
    CGFloat radius = host.layer.cornerRadius;
    WGPExpandGlass(role, &rect, &radius);
    CGRect frame = sibling ? [host convertRect:rect toView:parent] : rect;
    if (!p) {
        b.platter = p = [[WGPPlatter alloc] initWithFrame:frame];
        p.owner = owner;
        p.accessibilityIdentifier = @"com.ning.wechatglassplatter.single";
        p.autoresizingMask = sibling ? UIViewAutoresizingNone :
            (UIViewAutoresizingFlexibleWidth | UIViewAutoresizingFlexibleHeight);
    }
    UIUserInterfaceStyle style = host.traitCollection.userInterfaceStyle;
    if (!p.body.effect || p.style != style || !WGPEqual(p.body.effect, b.applied)) {
        p.body.effect = [WGPGlass materialForView:host];
        p.style = style;
        b.applied = (UIBlurEffect *)p.body.effect;
    }
    if (!p.body.effect) return;
    if (!CGRectEqualToRect(p.frame, frame)) p.frame = frame;
    if (!CGRectEqualToRect(p.body.frame, p.bounds)) p.body.frame = p.bounds;
    if (p.body.layer.cornerRadius != radius) p.body.layer.cornerRadius = radius;
    if (sibling) {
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
    if (p.alpha != 1) p.alpha = 1;
    WGPDisableNative(b);
    WGPPlainBase(b, owner, role);
    [b.glass drawOn:p rect:p.bounds radius:radius];
}

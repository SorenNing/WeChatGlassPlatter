// Included after carrier resolution. Never resize a native control or its hit area.
static CGRect WGPButtonFrame(UIView *host) {
    CGRect box = host.bounds, content = CGRectNull;
    BOOL title = NO, image = NO;
    if ([host isKindOfClass:UIButton.class]) {
        UIButton *btn = (UIButton *)host;
        title = btn.currentTitle.length || btn.currentAttributedTitle.length || btn.configuration.title.length;
        image = btn.currentImage || btn.configuration.image;
    }
    for (UIView *v in host.subviews) {
        if (v.hidden || CGRectIsEmpty(v.bounds)) continue;
        if ([v isKindOfClass:UILabel.class] && ((UILabel *)v).text.length) title = YES;
        else if ([v isKindOfClass:UIImageView.class] && ((UIImageView *)v).image) image = YES;
        else continue;
        CGRect f = [v convertRect:v.bounds toView:host];
        if (CGRectContainsRect(box,f)) content = CGRectUnion(content,f);
    }
    CGFloat w = box.size.width, h = box.size.height;
    if (!title && !image && !WGPIs(host,@"CameraScanBlurButtonWrapView") &&
        !WGPIs(host,@"_UIButtonBarButton")) return CGRectNull;
    BOOL compact = h <= 60 && w <= 150;
    if (!compact) return box;
    CGFloat ch = CGRectIsNull(content) ? 20 : content.size.height;
    CGFloat d = MIN(MIN(w,h),MAX(34,MIN(44,ch+12)));
    CGFloat width = !title ? d : (CGRectIsNull(content) ? w : MIN(w,MAX(d,content.size.width+22)));
    CGPoint center = CGRectIsNull(content) ? CGPointMake(CGRectGetMidX(box),CGRectGetMidY(box)) :
        CGPointMake(CGRectGetMidX(content),CGRectGetMidY(content));
    CGFloat x = MAX(CGRectGetMinX(box),MIN(CGRectGetMaxX(box)-width,center.x-width/2));
    CGFloat y = MAX(CGRectGetMinY(box),MIN(CGRectGetMaxY(box)-d,center.y-d/2));
    return CGRectMake(x,y,width,d);
}

static void WGPPlainBase(WGPBinding *b, WGPRole role) {
    UIView *v = b.host;
    UIColor *fill = v.backgroundColor;
    CGFloat white, alpha;
    if (fill && [[fill resolvedColorWithTraitCollection:v.traitCollection] getWhite:&white alpha:&alpha] && alpha > 0.001) {
        b.savedColor = fill; b.clearedColor = YES;
        v.backgroundColor = UIColor.clearColor;
    }
    if (role != WGPSearch && role != WGPBar) return;
    // Only decorative, empty background leaves. Never fade text, icons, masks or controls.
    for (UIView *child in v.subviews) {
        if (child.hidden || child.subviews.count || !WGPFrameMatches(child,v)) continue;
        NSString *n = NSStringFromClass(child.class);
        BOOL known = (role == WGPSearch && [n isEqualToString:@"_UISearchBarSearchFieldBackgroundView"]) ||
                     (role == WGPBar && [n isEqualToString:@"_UIBarBackgroundImageView"]);
        if (!known || child.alpha <= 0) continue;
        if (!b.faded) b.faded = [NSMapTable weakToStrongObjectsMapTable];
        [b.faded setObject:@(child.alpha) forKey:child];
        child.alpha = 0;
    }
}

static void WGPPin(UIView *owner, WGPBinding *b, WGPRole role) {
    UIView *host = b.host;
    CGRect rect = role == WGPButton ? WGPButtonFrame(host) : host.bounds;
    WGPPlatter *p = b.platter;
    if (CGRectIsNull(rect) && p && CGRectContainsRect(host.bounds,p.frame)) rect = p.frame;
    if (CGRectIsNull(rect) || CGRectIsEmpty(rect)) return;
    CGFloat radius = host.layer.cornerRadius;
    if (role == WGPButton || role == WGPSearch) radius = MIN(rect.size.width,rect.size.height)/2;
    else if (role == WGPBar) radius = 0;
    else if (radius < 1) radius = role == WGPChat || role == WGPComment ? 18 : 22;
    radius = MIN(radius,MIN(rect.size.width,rect.size.height)/2);
    if (!p) {
        b.platter = p = [[WGPPlatter alloc] initWithFrame:rect];
        p.owner = owner;
        p.autoresizingMask = role == WGPButton ? UIViewAutoresizingNone :
            (UIViewAutoresizingFlexibleWidth | UIViewAutoresizingFlexibleHeight);
    }
    UIUserInterfaceStyle style = host.traitCollection.userInterfaceStyle;
    if (!p.body.effect || p.style != style || !WGPEqual(p.body.effect,b.applied)) {
        p.body.effect = [WGPGlass materialForView:host];
        p.style = style; b.applied = (UIBlurEffect *)p.body.effect;
    }
    if (!p.body.effect) return;
    if (!CGRectEqualToRect(p.frame,rect)) p.frame = rect;
    if (!CGRectEqualToRect(p.body.frame,p.bounds)) p.body.frame = p.bounds;
    if (p.body.layer.cornerRadius != radius) p.body.layer.cornerRadius = radius;
    if (p.superview != host) [host insertSubview:p atIndex:0];
    else if (host.subviews.firstObject != p) [host sendSubviewToBack:p];
    if (p.hidden) p.hidden = NO;
    if (p.alpha != 1) p.alpha = 1;
    WGPPlainBase(b,role);
    [b.glass drawOn:p rect:p.bounds radius:radius];
}

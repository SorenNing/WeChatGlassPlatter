// Modified for WeChat GlassPlatter by Ning. Native carrier, no second backdrop.
// GlassPlatter df6eca8; rounded geometry and tile math from GlassSystemUI f48d33a.
// See Vendor/GlassPlatter for original files and attribution.
import Accelerate
import QuartzCore
import UIKit

@MainActor @objc(WGPGlass) public final class WGPGlass: NSObject {
    @objc(materialForView:) static func material(for view: UIView) -> UIBlurEffect {
        let dark = view.traitCollection.userInterfaceStyle == .dark
        return UIBlurEffect(style: dark ? .systemChromeMaterialDark : .systemChromeMaterialLight)
    }
    @objc(thinMaterialForView:) static func thinMaterial(for view: UIView) -> UIBlurEffect {
        let dark = view.traitCollection.userInterfaceStyle == .dark
        return UIBlurEffect(style: dark ? .systemThinMaterialDark : .systemThinMaterialLight)
    }
    private static let darkEdgeGlow: [CGFloat] = [53, 38, 25, 10, 8, 7, 6, 5, 4, 4, 3, 3, 2, 2, 2, 1, 1]
    private static let lightEdgeGlow: [CGFloat] = [43, 30, 17, 6, 4, 3, 2, 2, 1, 1]
    private struct BubbleTemplateKey: Hashable {
        let scale: Int
        let dark: Bool
    }
    private struct CacheBox {
        var edges: [EdgeKey: (shade: CGImage, glow: CGImage)] = [:]
        var shadows: [ShadowKey: CGImage] = [:]
        var bubbleEdges: [BubbleTemplateKey: (shade: CGImage, glow: CGImage, center: CGRect)] = [:]
        var bubbleShadow: (image: CGImage, center: CGRect, margin: CGFloat)?
    }
    private static var cache = CacheBox()
    private static var memoryObserver: NSObjectProtocol?
    private static let sRGBSpace: CGColorSpace? = CGColorSpace(name: CGColorSpace.sRGB)
    private let shadowLayer = CALayer()
    private let edgeShadeLayer = CALayer()
    private let edgeGlowLayer = CALayer()
    private struct EdgeKey: Hashable {
        let tileW, tileH, scale, radius: Int
        let dark: Bool
        let bubble: Bool
        init(_ tile: Tile, scale s: CGFloat, radius r: CGFloat, dark d: Bool, bubble b: Bool) {
            tileW = tile.width
            tileH = tile.height
            scale = Int((s * 10).rounded())
            radius = Int((r * 2).rounded())
            dark = d
            bubble = b
        }
    }
    private struct ShadowKey: Hashable {
        let tileW, tileH, radius: Int
        let bubble: Bool
        init(_ tile: Tile, radius r: CGFloat, bubble b: Bool) {
            tileW = tile.width
            tileH = tile.height
            radius = Int((r * 2).rounded())
            bubble = b
        }
    }
    private var edgeKey: EdgeKey?
    private var shadowKey: ShadowKey?
    private var lastShadow = true
    private var lastBubble = false

    // Keep both caps at native resolution. Only the middle of a constant strip
    // can expand. Short axes stay intact, even on a one-row menu.
    private struct Tile {
        let width, height, trimX, trimY: Int
        let center: CGRect
        init(_ size: CGSize, scale: CGFloat, cap: Int) {
            let w = Int((size.width * scale).rounded())
            let h = Int((size.height * scale).rounded())
            let tw = min(w, 2 * cap + 4), th = min(h, 2 * cap + 4)
            width = tw; height = th; trimX = w - tw; trimY = h - th
            let x = w > tw ? CGFloat(cap) / CGFloat(tw) : 0
            let y = h > th ? CGFloat(cap) / CGFloat(th) : 0
            center = CGRect(x: x, y: y, width: 1 - 2 * x, height: 1 - 2 * y)
        }
    }
    private var cornerRadius: CGFloat = 0
    private var bounds: CGRect = .zero
    private var displayScale: CGFloat = 1
    private var isDark = false

    @objc(detach) func detach() {
        for item in [edgeGlowLayer, edgeShadeLayer, shadowLayer] {
            item.removeFromSuperlayer()
            item.contents = nil
        }
        shadowLayer.mask = nil
        edgeKey = nil
        shadowKey = nil
    }

    // Only edge pixels and the outer shadow; the host draws its own live blur.
    @objc(drawOn:rect:radius:) func draw(on host: UIView, rect: CGRect, radius: CGFloat) {
        draw(on: host, rect: rect, radius: radius, shadow: true, bubble: false)
    }

    @objc(drawOn:rect:radius:shadow:) func draw(on host: UIView, rect: CGRect, radius: CGFloat, shadow withShadow: Bool) {
        draw(on: host, rect: rect, radius: radius, shadow: withShadow, bubble: false)
    }

    @objc(drawBubbleOn:rect:radius:shadow:) func drawBubble(on host: UIView, rect: CGRect, radius: CGFloat, shadow withShadow: Bool) {
        draw(on: host, rect: rect, radius: radius, shadow: withShadow, bubble: true)
    }

    private func draw(on host: UIView, rect: CGRect, radius: CGFloat, shadow withShadow: Bool, bubble isBubble: Bool) {
        if Self.memoryObserver == nil {
            Self.memoryObserver = NotificationCenter.default.addObserver(
                forName: UIApplication.didReceiveMemoryWarningNotification, object: nil, queue: .main
            ) { _ in
                Task { @MainActor in
                    Self.cache.edges.removeAll(keepingCapacity: false)
                    Self.cache.shadows.removeAll(keepingCapacity: false)
                    Self.cache.bubbleEdges.removeAll(keepingCapacity: false)
                    Self.cache.bubbleShadow = nil
                }
            }
        }
        guard rect.width >= 8, rect.height >= 8, rect.width <= 4096, rect.height <= 4096,
              rect.minX.isFinite, rect.minY.isFinite, radius.isFinite else { detach(); return }
        let scale = host.traitCollection.displayScale
        let nextScale = (scale >= 1 && scale <= 4) ? scale : 2
        let nextDark = host.traitCollection.userInterfaceStyle == .dark
        let nextRadius = min(max(radius, 0), min(128, min(rect.width, rect.height) / 2))
        let shadowReady = !withShadow ? (shadowLayer.superlayer == nil)
                                      : (shadowLayer.superlayer === host.layer && shadowLayer.contents != nil)
        if rect == bounds && nextScale == displayScale && nextDark == isDark &&
           withShadow == lastShadow && isBubble == lastBubble && abs(nextRadius - cornerRadius) < 0.01 &&
           edgeShadeLayer.superlayer === host.layer && edgeGlowLayer.superlayer === host.layer &&
           edgeShadeLayer.contents != nil && shadowReady {
            return
        }
        displayScale = nextScale
        isDark = nextDark
        bounds = rect
        cornerRadius = nextRadius
        lastShadow = withShadow
        lastBubble = isBubble
        CATransaction.begin()
        CATransaction.setDisableActions(true)
        defer { CATransaction.commit() }
        if withShadow {
            if shadowLayer.superlayer !== host.layer { host.layer.insertSublayer(shadowLayer, at: 0) }
        } else if shadowLayer.superlayer != nil {
            shadowLayer.removeFromSuperlayer()
            shadowLayer.contents = nil
            shadowLayer.mask = nil
            shadowKey = nil
        }
        if edgeShadeLayer.superlayer !== host.layer { host.layer.addSublayer(edgeShadeLayer) }
        if edgeGlowLayer.superlayer !== host.layer {
            host.layer.addSublayer(edgeGlowLayer)
        }
        // Avoid GPU offscreen plusL readback on high-frequency scrolling chat bubbles/replies.
        let targetFilter: Any? = isBubble ? nil : "plusL"
        if (edgeGlowLayer.compositingFilter as? String) != (targetFilter as? String) {
            edgeGlowLayer.compositingFilter = targetFilter
        }
        if edgeShadeLayer.contents == nil || edgeGlowLayer.contents == nil { edgeKey = nil }
        if withShadow && shadowLayer.contents == nil { shadowKey = nil }
        if isBubble {
            updateBubbleEdges()
            if withShadow { updateBubbleShadow() }
        } else {
            updateEdges(bubble: false)
            if withShadow { updateShadow(bubble: false) }
        }
    }

    // Fixed-size 9-slice template shared by ALL chat bubbles/replies (0 CPU work while scrolling).
    // Draws the outer dark rim strictly inside bounds [0..2px] so parent clipping never eats it.
    private func updateBubbleEdges() {
        let scale = displayScale
        let dark = isDark
        let tKey = BubbleTemplateKey(scale: Int((scale * 10).rounded()), dark: dark)
        let tpl: (shade: CGImage, glow: CGImage, center: CGRect)
        if let cached = Self.cache.bubbleEdges[tKey] {
            tpl = cached
        } else {
            guard let built = Self.buildBubbleEdgeTemplate(scale: scale, isDark: dark) else { return }
            Self.cache.bubbleEdges[tKey] = built
            tpl = built
        }
        edgeShadeLayer.contents = tpl.shade
        edgeGlowLayer.contents = tpl.glow
        edgeShadeLayer.frame = bounds
        edgeGlowLayer.frame = bounds
        edgeShadeLayer.contentsCenter = tpl.center
        edgeGlowLayer.contentsCenter = tpl.center
        edgeShadeLayer.contentsScale = scale
        edgeGlowLayer.contentsScale = scale
    }

    private func updateBubbleShadow() {
        let tpl: (image: CGImage, center: CGRect, margin: CGFloat)
        if let cached = Self.cache.bubbleShadow {
            tpl = cached
        } else {
            guard let built = Self.buildBubbleShadowTemplate() else { return }
            Self.cache.bubbleShadow = built
            tpl = built
        }
        if shadowLayer.mask != nil { shadowLayer.mask = nil }
        shadowLayer.contents = tpl.image
        shadowLayer.frame = bounds.insetBy(dx: -tpl.margin, dy: -tpl.margin)
        shadowLayer.contentsScale = 2
        shadowLayer.contentsCenter = tpl.center
    }

    private static func buildBubbleEdgeTemplate(scale: CGFloat, isDark: Bool) -> (shade: CGImage, glow: CGImage, center: CGRect)? {
        guard let space = Self.sRGBSpace else { return nil }
        // 40pt x 40pt template with 18pt corner radius -> cap = 19pt, center = 2pt stretchable strip.
        let bodyPt: CGFloat = 40
        let radiusPt: CGFloat = 18
        let px = Int((bodyPt * scale).rounded())
        guard px >= 16 else { return nil }
        var shade = [UInt8](repeating: 0, count: px * px * 4)
        var glow = [UInt8](repeating: 0, count: px * px * 4)
        let glowProfile = isDark ? darkEdgeGlow : lightEdgeGlow
        let radius = radiusPt * scale
        let half = CGFloat(px) / 2
        let straight = half - radius
        func profile(_ values: [CGFloat], at depth: CGFloat) -> CGFloat {
            let position = depth - 0.5
            guard position < CGFloat(values.count - 1) else { return 0 }
            if position <= 0 { return values[0] }
            let index = Int(position)
            let fraction = position - CGFloat(index)
            return values[index] + (values[index + 1] - values[index]) * fraction
        }
        for y in 0..<px {
            let dy = CGFloat(y) + 0.5 - half
            let sy: CGFloat = dy < 0 ? -1 : 1
            for x in 0..<px {
                let dx = CGFloat(x) + 0.5 - half
                let qx = abs(dx) - straight, qy = abs(dy) - straight
                let normalX: CGFloat, normalY: CGFloat, distance: CGFloat
                if qx > 0 && qy > 0 {
                    let length = (qx * qx + qy * qy).squareRoot()
                    distance = length - radius
                    normalX = qx / length
                    normalY = sy * qy / length
                } else if qx > qy {
                    distance = qx - radius
                    normalX = 1
                    normalY = 0
                } else {
                    distance = qy - radius
                    normalX = 0
                    normalY = sy
                }
                if distance > 0.5 { continue }
                let inside = ngRimCoverage(distance, normalX: normalX, normalY: normalY)
                if inside <= 0 { continue }
                let depth = max(-distance, 0)
                let nx2 = normalX * normalX
                let side = nx2 * nx2 * nx2
                let vertical: CGFloat = normalY == 0 ? 0 : (normalX == 0 ? 1 : pow(normalY * normalY, 0.8))
                // Draw crisp 1.5px dark glass rim strictly INSIDE bounds so it can never be clipped.
                var shadeAlpha: CGFloat = 0
                if depth < 2.2 {
                    let rimW = max(0, 1.0 - depth / 2.2)
                    shadeAlpha += rimW * (isDark ? (0.16 + 0.34 * side) : (0.16 + 0.18 * side)) * inside
                }
                if normalY < 0 {
                    let t = (depth - 22) / 14
                    shadeAlpha += 0.018 * exp(-t * t) * normalY * normalY * inside
                }
                if normalX != 0 {
                    let t = depth / 26
                    shadeAlpha += 0.022 * exp(-t * t) * normalX * normalX * inside
                }
                let rimFactor = max(vertical, 0.42)
                let glowMul: CGFloat = isDark ? 1.55 : 1.75
                let glowLevel = profile(glowProfile, at: depth) * rimFactor * inside * glowMul
                let off = (y * px + x) * 4
                shade[off + 3] = UInt8(min(max(shadeAlpha, 0), 1) * 255)
                let gByte = UInt8(min(max(glowLevel, 0), 255))
                glow[off] = gByte
                glow[off + 1] = gByte
                glow[off + 2] = gByte
                glow[off + 3] = gByte
            }
        }
        func makeImg(_ bytes: inout [UInt8]) -> CGImage? {
            bytes.withUnsafeMutableBytes { buf -> CGImage? in
                CGContext(data: buf.baseAddress, width: px, height: px, bitsPerComponent: 8, bytesPerRow: px * 4,
                          space: space, bitmapInfo: CGBitmapInfo.byteOrder32Little.rawValue | CGImageAlphaInfo.premultipliedFirst.rawValue)?.makeImage()
            }
        }
        guard let sImg = makeImg(&shade), let gImg = makeImg(&glow) else { return nil }
        let capFrac = (radiusPt + 1.0) / bodyPt
        let center = CGRect(x: capFrac, y: capFrac, width: 1 - 2 * capFrac, height: 1 - 2 * capFrac)
        return (sImg, gImg, center)
    }

    private static func buildBubbleShadowTemplate() -> (image: CGImage, center: CGRect, margin: CGFloat)? {
        let sigma: CGFloat = 2.4
        let offset: CGFloat = 5.0
        let margin: CGFloat = 12.0
        let barPt: CGFloat = 40.0
        let corner: CGFloat = 18.0
        let scale: CGFloat = 2.0
        let outerPt = barPt + 2 * margin
        let px = Int((outerPt * scale).rounded())
        let tile = Tile(CGSize(width: outerPt, height: outerPt), scale: scale, cap: px)
        guard let img = Self.shadowImage(tile: tile, bar: CGSize(width: barPt, height: barPt),
                                         cornerRadius: corner, margin: margin, sigma: sigma,
                                         offset: offset, opacity: 0.020, scale: scale) else { return nil }
        let capFrac = (margin + corner + 1.0) / outerPt
        let center = CGRect(x: capFrac, y: capFrac, width: 1 - 2 * capFrac, height: 1 - 2 * capFrac)
        return (img, center, margin)
    }

    private func updateEdges(bubble isBubble: Bool) {
        let scale = displayScale
        let frame = bounds.insetBy(dx: -1, dy: -1)
        let dark = isDark
        let cap = Int(ceil(max(cornerRadius * scale, 56) + scale)) + 3
        let tile = Tile(frame.size, scale: scale, cap: cap)
        let key = EdgeKey(tile, scale: scale, radius: cornerRadius, dark: dark, bubble: isBubble)
        if key != edgeKey || edgeShadeLayer.contents == nil || edgeGlowLayer.contents == nil {
            let pair: (shade: CGImage, glow: CGImage)
            if let cached = Self.cache.edges[key] {
                pair = cached
            } else {
                let body = bounds.offsetBy(dx: -frame.minX, dy: -frame.minY)
                let images = Self.edgeImages(tile: tile, body: body, radius: cornerRadius, scale: scale, isDark: dark, isBubble: isBubble)
                guard let shade = images.shade, let glow = images.glow else { return }
                pair = (shade, glow)
                if Self.cache.edges.count >= 128 { Self.cache.edges.removeAll(keepingCapacity: true) }
                Self.cache.edges[key] = pair
            }
            edgeKey = key
            edgeShadeLayer.contents = pair.shade
            edgeGlowLayer.contents = pair.glow
        }
        edgeShadeLayer.frame = frame; edgeGlowLayer.frame = frame
        edgeShadeLayer.contentsCenter = tile.center; edgeGlowLayer.contentsCenter = tile.center
        edgeShadeLayer.contentsScale = scale
        edgeGlowLayer.contentsScale = scale
    }

    private func updateShadow(bubble isBubble: Bool) {
        let size = bounds.size
        let sigma: CGFloat = 2.8
        let offset: CGFloat = 8.03
        let margin = (sigma * 3 + offset).rounded(.up)
        shadowLayer.frame = bounds.insetBy(dx: -margin, dy: -margin)
        if shadowLayer.mask != nil { shadowLayer.mask = nil }
        let outer = shadowLayer.bounds
        let body = outer.insetBy(dx: margin, dy: margin)
        let corner = min(max(cornerRadius, 0), min(body.width, body.height) / 2)
        // Preserve the 2x shadow, its offset and the complete rounded ends.
        // 8 sigma leaves < 1e-14 coverage outside the retained blur margin.
        let scale: CGFloat = 2
        let cap = Int(ceil((margin + corner + abs(offset) + 8 * sigma) * scale)) + 2
        let tile = Tile(outer.size, scale: scale, cap: cap)
        let key = ShadowKey(tile, radius: corner, bubble: isBubble)
        if key != shadowKey || shadowLayer.contents == nil {
            let image: CGImage
            if let cached = Self.cache.shadows[key] {
                image = cached
            } else {
                let bar = CGSize(width: size.width - CGFloat(tile.trimX) / scale,
                                 height: size.height - CGFloat(tile.trimY) / scale)
                let shadowOp: CGFloat = isBubble ? 0.022 : 0.012
                guard let built = Self.shadowImage(tile: tile, bar: bar, cornerRadius: corner, margin: margin, sigma: sigma,
                                                   offset: offset, opacity: shadowOp, scale: scale) else { return }
                if Self.cache.shadows.count >= 128 { Self.cache.shadows.removeAll(keepingCapacity: true) }
                Self.cache.shadows[key] = built
                image = built
            }
            shadowKey = key
            shadowLayer.contents = image
        }
        shadowLayer.contentsScale = scale
        shadowLayer.contentsCenter = tile.center
    }

    static func ngRimCoverage(_ distance: CGFloat, normalX: CGFloat, normalY: CGFloat) -> CGFloat {
        let major = max(abs(normalX), abs(normalY))
        let minor = min(abs(normalX), abs(normalY))
        let outer = (major + minor) / 2
        let offset = abs(distance)
        if offset >= outer { return distance < 0 ? 1 : 0 }
        if offset <= (major - minor) / 2 || minor < 0.0001 {
            return min(max(0.5 - distance / major, 0), 1)
        }
        let tail = outer - offset
        let area = tail * tail / (2 * major * minor)
        return distance < 0 ? 1 - area : area
    }

    private static func edgeImages(tile: Tile, body: CGRect, radius requestedRadius: CGFloat, scale: CGFloat, isDark: Bool, isBubble: Bool) -> (shade: CGImage?, glow: CGImage?) {
        let width = tile.width, height = tile.height
        guard width > 0, height > 0, let space = Self.sRGBSpace else { return (nil, nil) }
        var shade = [UInt8](repeating: 0, count: width * height * 4)
        var glow = [UInt8](repeating: 0, count: width * height * 4)
        let glowProfile = isDark ? darkEdgeGlow : lightEdgeGlow
        let radius = min(max(requestedRadius, 0), min(body.width, body.height) / 2) * scale
        let centerX = body.midX * scale, centerY = body.midY * scale
        let straightX = body.width * scale / 2 - radius
        let straightY = body.height * scale / 2 - radius
        func profile(_ values: [CGFloat], at depth: CGFloat) -> CGFloat {
            let position = depth - 0.5
            guard position < CGFloat(values.count - 1) else { return 0 }
            if position <= 0 { return values[0] }
            let index = Int(position)
            let fraction = position - CGFloat(index)
            return values[index] + (values[index + 1] - values[index]) * fraction
        }
        for y in 0..<height {
            let dy = CGFloat(y < height / 2 ? y : y + tile.trimY) + 0.5 - centerY
            for x in 0..<width {
                let dx = CGFloat(x < width / 2 ? x : x + tile.trimX) + 0.5 - centerX
                let qx = abs(dx) - straightX, qy = abs(dy) - straightY
                let sy: CGFloat = dy < 0 ? -1 : 1
                let normalX: CGFloat, normalY: CGFloat, distance: CGFloat
                if qx > 0 && qy > 0 {
                    let length = (qx * qx + qy * qy).squareRoot()
                    distance = length - radius
                    normalX = qx / length
                    normalY = sy * qy / length
                } else if qx > qy {
                    distance = qx - radius
                    normalX = 1
                    normalY = 0
                } else {
                    distance = qy - radius
                    normalX = 0
                    normalY = sy
                }
                if distance < -56 || distance > 3 { continue }
                let nx2 = normalX * normalX
                let side = nx2 * nx2 * nx2
                let vertical: CGFloat = normalY == 0 ? 0 : (normalX == 0 ? 1 : pow(normalY * normalY, 0.8))
                var shadeAlpha: CGFloat = 0
                var glowLevel: CGFloat = 0
                let inside = ngRimCoverage(distance, normalX: normalX, normalY: normalY)
                let near = ngRimCoverage(distance - 1, normalX: normalX, normalY: normalY)
                let far = ngRimCoverage(distance - 2, normalX: normalX, normalY: normalY)
                if isBubble {
                    shadeAlpha = (near - inside) * (isDark ? (0.18 + 0.58 * side) : (0.18 + 0.22 * side))
                        + (far - near) * (isDark ? (0.09 + 0.28 * side) : (0.09 + 0.11 * side))
                } else {
                    shadeAlpha = (near - inside) * (isDark ? 0.70 * side : 0.12 + 0.23 * side)
                        + (far - near) * (isDark ? 0.34 * side : 0.06 + 0.11 * side)
                }
                if inside > 0 {
                    let depth = max(-distance, 0)
                    let glowMul: CGFloat = isBubble ? (isDark ? 1.55 : 1.75) : 1.0
                    let rimFactor: CGFloat = isBubble ? max(vertical, 0.38) : vertical
                    glowLevel = profile(glowProfile, at: depth) * rimFactor * inside * glowMul
                    if normalY < 0 {
                        let t = (depth - 33) / 18
                        shadeAlpha += (isBubble ? 0.022 : 0.016) * exp(-t * t) * normalY * normalY * inside
                    }
                    if normalX != 0 {
                        let t = depth / 35
                        shadeAlpha += (isBubble ? 0.028 : 0.021) * exp(-t * t) * normalX * normalX * inside
                    }
                }
                let offset = (y * width + x) * 4
                let shadeByte = UInt8(min(max(shadeAlpha, 0), 1) * 255)
                shade[offset + 3] = shadeByte
                let glowByte = UInt8(min(max(glowLevel, 0), 255))
                glow[offset] = glowByte
                glow[offset + 1] = glowByte
                glow[offset + 2] = glowByte
                glow[offset + 3] = glowByte
            }
        }
        func image(_ bytes: inout [UInt8]) -> CGImage? {
            bytes.withUnsafeMutableBytes { buffer -> CGImage? in
                CGContext(data: buffer.baseAddress, width: width, height: height, bitsPerComponent: 8, bytesPerRow: width * 4,
                          space: space, bitmapInfo: CGBitmapInfo.byteOrder32Little.rawValue | CGImageAlphaInfo.premultipliedFirst.rawValue)?.makeImage()
            }
        }
        return (image(&shade), image(&glow))
    }

    private static func shadowImage(tile: Tile, bar: CGSize, cornerRadius: CGFloat, margin: CGFloat, sigma: CGFloat, offset: CGFloat, opacity: CGFloat, scale: CGFloat) -> CGImage? {
        let width = tile.width, height = tile.height
        let rows = max(Int((bar.height * scale).rounded()), 1)
        guard width > 0, height > 0 else { return nil }
        let spread = max(sigma * scale, 0.5) * 2.0.squareRoot()
        let radius = min(max(cornerRadius, 0), min(bar.width, bar.height) / 2) * scale
        let left = margin * scale
        // The vertical kernel depends only on pixel - row, not on the image
        // dimensions. Accumulate a single horizontal scanline into its support.
        let top = (margin + offset) * scale
        let sd = max(sigma * scale, 0.5)
        let norm = 1 / (sd * (2 * CGFloat.pi).squareRoot())
        let first = Int(floor(top - 8 * sd)), last = Int(ceil(top + 8 * sd))
        let weights: [Float] = (first...last).map { delta in
            let d = (CGFloat(delta) - top) / sd
            return Float(norm * exp(-0.5 * d * d))
        }
        var line = [Float](repeating: 0, count: width)
        let slots = min(height, weights.count)
        var coverage = [Float](repeating: 0, count: slots * width)
        var bytes = [UInt8](repeating: 0, count: height * width * 4)
        let halfHeight = bar.height * scale / 2
        let right = left + bar.width * scale
        var previous: CGFloat = -1
        coverage.withUnsafeMutableBufferPointer { output in
            guard let base = output.baseAddress else { return }
            // Flush each row as soon as its last contribution arrives, punching out the body hole
            // directly in the bitmap to avoid GPU offscreen CAShapeLayer masking.
            let bodyTop = left
            let bodyBottom = left + bar.height * scale
            let cx = left + bar.width * scale / 2
            let cy = bodyTop + bar.height * scale / 2
            let sx = max(bar.width * scale / 2 - radius, 0)
            let sy = max(bar.height * scale / 2 - radius, 0)
            let r2 = radius * radius
            func flush(_ pixel: Int) {
                let src = base.advanced(by: (pixel % slots) * width)
                let start = pixel * width * 4 + 3
                let py = CGFloat(pixel) + 0.5
                let inY = py > bodyTop && py < bodyBottom
                let qy = max(abs(py - cy) - sy, 0)
                let qy2 = qy * qy
                for i in 0..<width {
                    var alpha: UInt8 = UInt8(min(max(CGFloat(src[i]) * opacity, 0), 1) * 255 + 0.5)
                    if inY && alpha > 0 {
                        let px = CGFloat(i) + 0.5
                        if px > left && px < right {
                            let qx = max(abs(px - cx) - sx, 0)
                            if qx * qx + qy2 < r2 { alpha = 0 }
                        }
                    }
                    bytes[start + i * 4] = alpha
                    src[i] = 0
                }
            }
            for row in 0..<rows {
                let y = max(0, abs(CGFloat(row) + 0.5 - halfHeight) - (halfHeight - radius))
                if y != previous {
                    previous = y
                    let half = max(radius * radius - y * y, 0).squareRoot()
                    let start = left + radius - half, end = right - radius + half
                    let halfW = (width + 1) / 2
                    for column in 0..<halfW {
                        let x = CGFloat(column) + 0.5
                        let uStart = (x - start) / spread
                        let uEnd = (x - end) / spread
                        let e1: CGFloat = uEnd <= -6 ? 2 : (uEnd >= 6 ? 0 : erfc(uEnd))
                        let e2: CGFloat = uStart <= -6 ? 2 : (uStart >= 6 ? 0 : erfc(uStart))
                        let val = Float(0.5 * (e1 - e2))
                        line[column] = val
                        let mirror = width - 1 - column
                        if mirror != column { line[mirror] = val }
                    }
                }
                let lo = max(0, row + first), hi = min(height, row + last + 1)
                for pixel in lo..<hi {
                    var weight = weights[pixel - row - first]
                    let dest = base.advanced(by: (pixel % slots) * width)
                    vDSP_vsma(line, 1, &weight, dest, 1, dest, 1, vDSP_Length(width))
                }
                flush(lo)
            }
            for pixel in (rows + first)..<height { flush(pixel) }
        }
        guard let space = Self.sRGBSpace else { return nil }
        return bytes.withUnsafeMutableBytes { buffer -> CGImage? in
            CGContext(data: buffer.baseAddress, width: width, height: height, bitsPerComponent: 8, bytesPerRow: width * 4, space: space, bitmapInfo: CGImageAlphaInfo.premultipliedLast.rawValue)?.makeImage()
        }
    }
}

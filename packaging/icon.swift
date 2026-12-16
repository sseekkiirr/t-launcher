import AppKit

let output = URL(fileURLWithPath: CommandLine.arguments[1])
func color(_ value: Int) -> NSColor {
    NSColor(srgbRed: CGFloat((value >> 16) & 255)/255,
            green: CGFloat((value >> 8) & 255)/255,
            blue: CGFloat(value & 255)/255, alpha: 1)
}

for points in [16,32,128,256,512] {
    for scale in [1,2] {
        let width = points * scale
        let bitmap = NSBitmapImageRep(bitmapDataPlanes: nil, pixelsWide: width, pixelsHigh: width,
            bitsPerSample: 8, samplesPerPixel: 4, hasAlpha: true, isPlanar: false,
            colorSpaceName: .deviceRGB, bytesPerRow: 0, bitsPerPixel: 0)!
        let ctx = NSGraphicsContext(bitmapImageRep: bitmap)!
        NSGraphicsContext.current = ctx
        ctx.cgContext.scaleBy(x: CGFloat(width)/1024, y: CGFloat(width)/1024)
        let tile = NSBezierPath(roundedRect: NSRect(x: 99, y: 99, width: 826, height: 826),
                                 xRadius: 190, yRadius: 190)
        NSGradient(starting: color(0xd3c4ff), ending: color(0x9271f0))!.draw(in: tile, angle: -75)
        let panel = NSBezierPath(roundedRect: NSRect(x: 195, y: 242, width: 634, height: 540),
                                xRadius: 92, yRadius: 92)
        color(0x1a1928).setFill()
        panel.fill()
        let prompt = NSBezierPath()
        prompt.lineCapStyle = .round
        prompt.lineJoinStyle = .round
        prompt.lineWidth = 64
        prompt.move(to: NSPoint(x: 334,y: 630))
        prompt.line(to: NSPoint(x: 470,y: 513))
        prompt.line(to: NSPoint(x: 334,y: 396))
        color(0xe9e3ff).setStroke()
        prompt.stroke()
        let cursor = NSBezierPath(roundedRect: NSRect(x: 512,y: 366,width: 183,height: 64),
                                  xRadius: 28, yRadius: 28)
        color(0x7fe2c4).setFill()
        cursor.fill()
        NSGraphicsContext.current = nil
        let suffix = scale == 2 ? "@2x" : ""
        let file = output.appendingPathComponent("icon_\(points)x\(points)\(suffix).png")
        try bitmap.representation(using: .png, properties: [:])!.write(to: file)
    }
}

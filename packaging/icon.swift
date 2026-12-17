import AppKit

let output = URL(fileURLWithPath: CommandLine.arguments[1])
func color(_ value: Int) -> NSColor {
    NSColor(srgbRed: CGFloat((value >> 16) & 255)/255,
        green: CGFloat((value >> 8) & 255)/255,
        blue: CGFloat(value & 255)/255, alpha: 1)
}

func render(width: Int, transparent: Bool, file: URL) throws {
    let bitmap = NSBitmapImageRep(bitmapDataPlanes: nil, pixelsWide: width, pixelsHigh: width,
        bitsPerSample: 8, samplesPerPixel: 4, hasAlpha: true, isPlanar: false,
        colorSpaceName: .deviceRGB, bytesPerRow: 0, bitsPerPixel: 0)!
    let ctx = NSGraphicsContext(bitmapImageRep: bitmap)!
    NSGraphicsContext.current = ctx
    ctx.cgContext.scaleBy(x: CGFloat(width)/1024, y: CGFloat(width)/1024)
    let canvas = ctx.cgContext
    canvas.translateBy(x: 0, y: 1024)
    canvas.scaleBy(x: 1, y: -1)
    if !transparent {
        let tile = NSBezierPath(roundedRect: NSRect(x: 99, y: 99, width: 826, height: 826),
                                xRadius: 190, yRadius: 190)
        NSColor.white.setFill()
        tile.fill()
    } else {
        canvas.translateBy(x: 512, y: 512)
        canvas.scaleBy(x: 1.4, y: 1.4)
        canvas.translateBy(x: -512, y: -512)
    }

    let ink = color(0x102c4a)
    let blue = color(0x0877de)
    let line: CGFloat = width <= 32 ? 57 : 47
    canvas.setLineJoin(.round)
    canvas.setLineCap(.round)
    canvas.setLineWidth(line)
    canvas.setStrokeColor(ink.cgColor)

    // The hull and fins share a diagonal axis from lower left to upper right.
    canvas.move(to: CGPoint(x: 369, y: 546))
    canvas.addCurve(to: CGPoint(x: 798, y: 226),
                    control1: CGPoint(x: 433, y: 336), control2: CGPoint(x: 602, y: 214))
    canvas.addCurve(to: CGPoint(x: 478, y: 655),
                    control1: CGPoint(x: 810, y: 422), control2: CGPoint(x: 688, y: 591))
    canvas.closePath()
    canvas.strokePath()

    canvas.move(to: CGPoint(x: 369, y: 546))
    canvas.addLine(to: CGPoint(x: 220, y: 546))
    canvas.addCurve(to: CGPoint(x: 431, y: 410),
                    control1: CGPoint(x: 264, y: 450), control2: CGPoint(x: 340, y: 397))
    canvas.move(to: CGPoint(x: 478, y: 655))
    canvas.addLine(to: CGPoint(x: 478, y: 804))
    canvas.addCurve(to: CGPoint(x: 614, y: 593),
                    control1: CGPoint(x: 574, y: 760), control2: CGPoint(x: 627, y: 684))
    canvas.strokePath()

    canvas.setStrokeColor(blue.cgColor)
    canvas.setLineWidth(line * 0.88)
    canvas.strokeEllipse(in: CGRect(x: 551, y: 351, width: 122, height: 122))

    // Terminal prompt below the rocket.
    canvas.setLineWidth(line * 1.08)
    canvas.move(to: CGPoint(x: 221, y: 650))
    canvas.addLine(to: CGPoint(x: 303, y: 724))
    canvas.addLine(to: CGPoint(x: 221, y: 798))
    canvas.move(to: CGPoint(x: 338, y: 798))
    canvas.addLine(to: CGPoint(x: 382, y: 798))
    canvas.strokePath()
    NSGraphicsContext.current = nil
    try bitmap.representation(using: .png, properties: [:])!.write(to: file)
}

for points in [16, 32, 128, 256, 512] {
    for scale in [1, 2] {
        let suffix = scale == 2 ? "@2x" : ""
        let file = output.appendingPathComponent("icon_\(points)x\(points)\(suffix).png")
        try render(width: points * scale, transparent: false, file: file)
    }
}
if CommandLine.arguments.count > 2 {
    let file = URL(fileURLWithPath: CommandLine.arguments[2])
    try render(width: 1024, transparent: false, file: file)
}
if CommandLine.arguments.count > 3 {
    let file = URL(fileURLWithPath: CommandLine.arguments[3])
    try render(width: 256, transparent: false, file: file)
}

// Cuts the video: swiftc -O video/edit.swift -o video/build/edit && video/build/edit video [out.mp4]
import AVFoundation
import AppKit
import CoreImage
import CoreImage.CIFilterBuiltins

let root = URL(fileURLWithPath: CommandLine.arguments[1])
let out = CommandLine.arguments.count > 2 ? URL(fileURLWithPath: CommandLine.arguments[2]) : root.appendingPathComponent("build/void.mp4")
let W = 1080.0, H = 1920.0, fps = 60
let full = CGRect(x: 0, y: 0, width: W, height: H)

struct View { var x, y, z: Double }           // centre as a fraction of the clip (y down), zoom
enum Source { case clip(String, Double, Double), game(String, Int), black }   // clip: start, rate
struct Shot {
    var at, len: Double; var src: Source
    var a = View(x: 0.5, y: 0.5, z: 1), b: View? = nil
    var gain = 1.0, black = 0.04, punch = 0.0
    var move: ClosedRange<Double>? = nil     // seconds during which a turns into b, default the whole shot
    var dissolve = 0.0                       // seconds, in the frame's own grain
    var corner = false                       // also dissolve the top left corner, to hide a table leg
    var edge = [18, 18, 18, 18]              // depth of the pixel frame around filmed shots, in cells: top, right, bottom, left
}
let shots: [Shot] = [
    Shot(at: 0, len: 2.5, src: .game("intro", 0), dissolve: 0.7),
    Shot(at: 2.5, len: 2.25, src: .clip("7598", 0.4, 1), a: View(x: 0.45, y: 0.5, z: 1), gain: 1.3, black: 0.42, dissolve: 0.5),
    Shot(at: 4.75, len: 0.75, src: .clip("7589", 2.02, 1), a: View(x: 0.56, y: 0.41, z: 1.4), b: View(x: 0.56, y: 0.4, z: 1.46), gain: 1.15, black: 0.07),
    Shot(at: 5.5, len: 4, src: .clip("7597", 0.6, 1.02), a: View(x: 0.36, y: 0.53, z: 1.15), b: View(x: 0.41, y: 0.67, z: 1.5), gain: 1.2, black: 0.09, move: 2.1...2.9),
    Shot(at: 9.5, len: 1, src: .game("bump", 15), punch: 0.06),
    Shot(at: 10.5, len: 1, src: .clip("7591", 1.22, 1), a: View(x: 0.7, y: 0.5, z: 1.35), gain: 1.2, black: 0.08, punch: 0.05),
    Shot(at: 11.5, len: 1, src: .clip("7592", 5.28, 1), a: View(x: 0.42, y: 0.54, z: 1.25), gain: 1.2, black: 0.12, punch: 0.05),
    Shot(at: 12.5, len: 1.5, src: .game("ramp", 0), punch: 0.06),
    // Every press of LAUNCH has to show its ball: released on the beat at 14.5 s.
    Shot(at: 14, len: 1, src: .clip("7588", 1.49, 1), a: View(x: 0.47, y: 0.47, z: 1.25), gain: 1.2, black: 0.09, punch: 0.05),
    Shot(at: 15, len: 1, src: .game("multi", 20), punch: 0.08),
    Shot(at: 16, len: 0.5, src: .clip("7591", 3.77, 1), a: View(x: 0.68, y: 0.56, z: 1.5), gain: 1.2, black: 0.08, punch: 0.05),
    Shot(at: 16.5, len: 1, src: .game("multi", 85), punch: 0.06),
    Shot(at: 17.5, len: 0.5, src: .clip("7592", 7.2, 1), a: View(x: 0.4, y: 0.6, z: 1.4), gain: 1.2, black: 0.12, punch: 0.05),
    Shot(at: 18, len: 1, src: .game("raider", 68), punch: 0.08),
    Shot(at: 19, len: 0.5, src: .clip("7591", 4.32, 1), a: View(x: 0.66, y: 0.58, z: 1.75), gain: 1.2, black: 0.08, punch: 0.05),
    Shot(at: 19.5, len: 1, src: .game("drain", 48)),
    Shot(at: 20.5, len: 0.5, src: .black),
    Shot(at: 21, len: 1.5, src: .clip("7599", 2.0, 1.4), a: View(x: 0.68, y: 0.37, z: 1.35), b: View(x: 0.4, y: 0.4, z: 1.3), gain: 1.2, black: 0.09, dissolve: 0.35, edge: [24, 34, 90, 24]),
    Shot(at: 22.5, len: 2, src: .clip("7593", 9.9, 0.6), a: View(x: 0.38, y: 0.42, z: 1.3), b: View(x: 0.36, y: 0.44, z: 1.3), gain: 1.2, black: 0.09, dissolve: 0.3, corner: true, edge: [34, 26, 40, 30]),
    Shot(at: 24.5, len: 3.5, src: .game("outro", 0), dissolve: 0.5),
]
struct Caption { var text: String; var from, to: Double; var y = 528.0 }
let captions = [Caption(text: "FOUR REAL BUTTONS", from: 10.5, to: 12.5, y: 290),
                Caption(text: "FITS ON YOUR DESK", from: 22.7, to: 24.5, y: 215)]

// Look: everything grey except the red button. Skin and warm light sit at a
// more orange hue, so they lose their colour.
func smooth(_ a: Double, _ b: Double, _ x: Double) -> Double { let t = min(max((x - a) / (b - a), 0), 1); return t * t * (3 - 2 * t) }
func cube(gain: Double, black: Double, red: Double?) -> CIFilter {
    let n = 48; var d = [Float](); d.reserveCapacity(n * n * n * 4)
    for bi in 0..<n { for gi in 0..<n { for ri in 0..<n {
        let r = Double(ri) / Double(n - 1), g = Double(gi) / Double(n - 1), b = Double(bi) / Double(n - 1)
        let mx = max(r, g, b), mn = min(r, g, b), c = mx - mn
        var h = 0.0
        if c > 0 { h = mx == r ? (g - b) / c * 60 : mx == g ? 120 + (b - r) / c * 60 : 240 + (r - g) / c * 60 }
        let sat = mx > 0 ? c / mx : 0
        if h > 180 { h -= 360 }
        let keep = red == nil ? 0 : smooth(-45, -30, h) * (1 - smooth(red! < 0.5 ? 9 : 5, red! < 0.5 ? 14 : 9, h)) * smooth(red!, red! + 0.16, sat) * smooth(0.12, 0.28, mx)
        var y = (0.45 * r + 0.52 * g + 0.03 * b) * gain
        y = min(max((y - black) / (1 - black), 0), 1)
        y = y + 0.35 * (smooth(0, 1, y) - y)
        y = 1 - pow(1 - y, 1.15)
        let v = min(1, mx * 1.12)
        d += [Float(y + (v - y) * keep), Float(y + (v * 0.10 - y) * keep), Float(y + (v * 0.09 - y) * keep), 1]
    } } }
    let f = CIFilter(name: "CIColorCube")!
    f.setValue(n, forKey: "inputCubeDimension"); f.setValue(d.withUnsafeBufferPointer { Data(buffer: $0) }, forKey: "inputCubeData")
    return f
}

let space = CGColorSpace(name: CGColorSpace.itur_709)!
let ctx = CIContext(options: [.workingColorSpace: NSNull(), .cacheIntermediates: false])

final class Clip {
    let gen: AVAssetImageGenerator; var last = -1; var image: CIImage?
    init(_ n: String) {
        gen = AVAssetImageGenerator(asset: AVURLAsset(url: root.appendingPathComponent("footage/IMG_\(n).MOV")))
        gen.appliesPreferredTrackTransform = true
        gen.requestedTimeToleranceBefore = .zero; gen.requestedTimeToleranceAfter = .zero
    }
    func at(_ t: Double) -> CIImage {
        let k = Int(t * 30 + 0.01)
        if k != last { image = CIImage(cgImage: try! gen.copyCGImage(at: CMTime(value: CMTimeValue(k * 20 + 5), timescale: 600), actualTime: nil), options: [.colorSpace: NSNull()]); last = k }
        return image!
    }
}
func font(_ file: String, _ size: Double) -> NSFont {
    let data = try! Data(contentsOf: root.deletingLastPathComponent().appendingPathComponent("site/assets/\(file)"))
    guard let d = CTFontManagerCreateFontDescriptorFromData(data as CFData) else { fatalError("font \(file)") }
    return CTFontCreateWithFontDescriptor(d, size, nil) as NSFont
}
func draw(_ f: (CGContext) -> Void) -> CIImage {
    let c = CGContext(data: nil, width: Int(W), height: Int(H), bitsPerComponent: 8, bytesPerRow: 0, space: CGColorSpaceCreateDeviceRGB(), bitmapInfo: CGImageAlphaInfo.premultipliedLast.rawValue)!
    NSGraphicsContext.current = NSGraphicsContext(cgContext: c, flipped: false)
    f(c); return CIImage(cgImage: c.makeImage()!, options: [.colorSpace: NSNull()])
}
func text(_ s: String, _ f: NSFont, _ color: NSColor, y: Double, kern: Double = 0) {
    let a = NSAttributedString(string: s, attributes: [.font: f, .foregroundColor: color, .kern: kern])
    a.draw(at: NSPoint(x: (W - a.size().width + kern) / 2, y: y))
}
let pixel = font("void.woff", 60), mono = font("departure-mono.woff2", 44)
let labels = captions.map { c in draw { g in
    let w = NSAttributedString(string: c.text, attributes: [.font: pixel, .kern: 6]).size().width
    g.setFillColor(.black)
    g.addPath(CGPath(roundedRect: CGRect(x: (W - w) / 2 - 48, y: c.y - 58, width: w + 90, height: 116), cornerWidth: 58, cornerHeight: 58, transform: nil)); g.fillPath()
    text(c.text, pixel, .white, y: c.y - pixel.boundingRectForFont.height / 2, kern: 6)
} }
func wordmark(_ g: CGContext, y: Double, scale: Double) {   // from site/index.html
    g.saveGState(); g.translateBy(x: W / 2, y: y); g.scaleBy(x: scale, y: -scale); g.translateBy(x: -286, y: 0)
    g.setStrokeColor(.white); g.setFillColor(.white); g.setLineCap(.round); g.setLineJoin(.round)
    g.setLineWidth(10); g.move(to: CGPoint(x: 117, y: -18)); g.addLine(to: CGPoint(x: 147, y: 18)); g.addLine(to: CGPoint(x: 177, y: -18)); g.strokePath()
    g.setLineWidth(9); g.strokeEllipse(in: CGRect(x: 222.5, y: -23.5, width: 47, height: 47))
    g.saveGState(); g.concatenate(CGAffineTransform(a: 1, b: -0.4, c: 0, d: 1, tx: 246, ty: 0)); g.setLineWidth(2.4); g.strokeEllipse(in: CGRect(x: -58, y: -8, width: 116, height: 16)); g.restoreGState()
    g.fill(CGRect(x: 325, y: -22, width: 11, height: 44))
    let d = CGMutablePath()
    d.move(to: CGPoint(x: 384, y: -22)); d.addLine(to: CGPoint(x: 438, y: -22)); d.addArc(center: CGPoint(x: 438, y: 0), radius: 22, startAngle: -.pi / 2, endAngle: .pi / 2, clockwise: false); d.addLine(to: CGPoint(x: 384, y: 22)); d.closeSubpath()
    d.move(to: CGPoint(x: 395, y: -13)); d.addLine(to: CGPoint(x: 395, y: 13)); d.addLine(to: CGPoint(x: 438, y: 13)); d.addArc(center: CGPoint(x: 438, y: 0), radius: 13, startAngle: .pi / 2, endAngle: -.pi / 2, clockwise: true); d.closeSubpath()
    g.addPath(d); g.fillPath(using: .evenOdd); g.restoreGState()
}
// Titles over the planet. Each appears in the frame's grain.
struct Title { var from, to: Double; var image: CIImage }
let titles = [
    Title(from: 1, to: 2.5, image: draw { g in wordmark(g, y: 1450, scale: 2.2) }),
    Title(from: 1.5, to: 2.5, image: draw { _ in text("DEEP SPACE PINBALL", pixel, .white, y: 1270, kern: 6) }),
    Title(from: 24.75, to: 28, image: draw { g in wordmark(g, y: 880, scale: 2.2) }),
    Title(from: 25.25, to: 28, image: draw { g in   // the red button from the website
        let w = NSAttributedString(string: "BUILD YOUR OWN", attributes: [.font: pixel, .kern: 6]).size().width
        g.setFillColor(CGColor(red: 0.827, green: 0.082, blue: 0.106, alpha: 1))
        g.addPath(CGPath(roundedRect: CGRect(x: (W - w) / 2 - 60, y: 610, width: w + 114, height: 132), cornerWidth: 66, cornerHeight: 66, transform: nil)); g.fillPath()
        text("BUILD YOUR OWN", pixel, .white, y: 676 - pixel.boundingRectForFont.height / 2, kern: 6)
        text("timlikes.tech/flipper", mono, .white, y: 500)
    }),
]

// The pixel frame: black that breaks up into the picture, like the header of
// the website. One cell is 6 px, the size of its 2 px grain on a phone.
let cell = 6, CW = Int(W) / cell, CH = Int(H) / cell
func grain(_ x: Int, _ y: Int) -> Double {
    var h = UInt32(x + 4096) &+ UInt32(y + 65536) &* 8192
    h ^= h >> 16; h = h &* 0x7feb352d; h ^= h >> 15; h = h &* 0x846ca68b; h ^= h >> 16
    return Double(h & 65535) / 65536
}
func cells(_ lit: (Int, Int) -> Bool) -> CIImage {
    var d = [UInt8](repeating: 0, count: CW * CH)
    for y in 0..<CH { for x in 0..<CW where lit(x, y) { d[y * CW + x] = 255 } }
    return CIImage(bitmapData: Data(d), bytesPerRow: CW, size: CGSize(width: CW, height: CH), format: .L8, colorSpace: nil)
        .samplingNearest().transformed(by: CGAffineTransform(scaleX: CGFloat(cell), y: CGFloat(cell)))
}
func frameMask(_ e: [Int], corner: Bool) -> CIImage {
    cells { x, y in
        let near = [(y, e[0]), (CW - 1 - x, e[1]), (CH - 1 - y, e[2]), (x, e[3])]
        var open = 1.0
        for (d, depth) in near { open *= smooth(3, Double(depth), Double(d)) }
        if corner { open *= smooth(74, 100, Double(x) + 0.63 * Double(y)) }
        return grain(x, y) < open
    }
}
func blend(_ top: CIImage, _ under: CIImage, _ mask: CIImage) -> CIImage {
    top.applyingFilter("CIBlendWithMask", parameters: [kCIInputBackgroundImageKey: under, kCIInputMaskImageKey: mask]).cropped(to: full)
}
let blackness = CIImage(color: .black).cropped(to: full), clear = CIImage(color: .clear).cropped(to: full)

// Output
try? FileManager.default.removeItem(at: out)
let writer = try! AVAssetWriter(outputURL: out, fileType: .mp4)
let colour: [String: Any] = [AVVideoColorPrimariesKey: AVVideoColorPrimaries_ITU_R_709_2, AVVideoTransferFunctionKey: AVVideoTransferFunction_ITU_R_709_2, AVVideoYCbCrMatrixKey: AVVideoYCbCrMatrix_ITU_R_709_2]
let vin = AVAssetWriterInput(mediaType: .video, outputSettings: [AVVideoCodecKey: AVVideoCodecType.h264, AVVideoWidthKey: Int(W), AVVideoHeightKey: Int(H), AVVideoColorPropertiesKey: colour,
    AVVideoCompressionPropertiesKey: [AVVideoAverageBitRateKey: 18_000_000, AVVideoProfileLevelKey: AVVideoProfileLevelH264HighAutoLevel, AVVideoExpectedSourceFrameRateKey: fps]])
let ad = AVAssetWriterInputPixelBufferAdaptor(assetWriterInput: vin, sourcePixelBufferAttributes: [kCVPixelBufferPixelFormatTypeKey as String: kCVPixelFormatType_32BGRA, kCVPixelBufferWidthKey as String: Int(W), kCVPixelBufferHeightKey as String: Int(H)])
let ain = AVAssetWriterInput(mediaType: .audio, outputSettings: [AVFormatIDKey: kAudioFormatMPEG4AAC, AVSampleRateKey: 48000, AVNumberOfChannelsKey: 2, AVEncoderBitRateKey: 256000])
writer.add(vin); writer.add(ain); writer.shouldOptimizeForNetworkUse = true
let music = AVURLAsset(url: root.appendingPathComponent("build/music.wav"))
let reader = try! AVAssetReader(asset: music)
let mout = AVAssetReaderTrackOutput(track: music.tracks(withMediaType: .audio)[0], outputSettings: [AVFormatIDKey: kAudioFormatLinearPCM, AVLinearPCMBitDepthKey: 16, AVLinearPCMIsFloatKey: false, AVLinearPCMIsBigEndianKey: false, AVLinearPCMIsNonInterleaved: false])
reader.add(mout); reader.startReading()
writer.startWriting(); writer.startSession(atSourceTime: .zero)
let done = DispatchSemaphore(value: 0)
ain.requestMediaDataWhenReady(on: DispatchQueue(label: "audio")) {
    while ain.isReadyForMoreMediaData { if let b = mout.copyNextSampleBuffer() { ain.append(b) } else { ain.markAsFinished(); done.signal(); return } }
}

var n = 0, previous = blackness
for s in shots {
    precondition(abs(Double(n) / Double(fps) - s.at) < 1e-6, "gap before \(s.at)")
    var clip: Clip?, raw: Data?
    var red: Double?   // lowest saturation that stays red, for the clips that show the LAUNCH button
    if case .clip(let name, _, _) = s.src { red = ["7588": 0.46, "7593": 0.42, "7597": 0.46][name] }
    var mask: CIImage?   // rendered scenes fill the picture
    if case .clip = s.src { mask = frameMask(s.edge, corner: s.corner) }
    var last = blackness
    let grey = cube(gain: s.gain, black: s.black, red: nil)
    let look = cube(gain: s.gain, black: s.black, red: red)
    if case .clip(let name, _, _) = s.src { clip = Clip(name) }
    if case .game(let name, _) = s.src { raw = try! Data(contentsOf: root.appendingPathComponent("build/\(name).raw"), options: .alwaysMapped) }
    for i in 0..<Int((s.len * Double(fps)).rounded()) { autoreleasepool {
        let t = Double(i) / Double(fps), e = s.move.map { smooth($0.lowerBound, $0.upperBound, t) } ?? smooth(0, 1, t / s.len), punch = 1 + s.punch * exp(-t * 9)
        var im: CIImage
        switch s.src {
        case .clip(_, let start, let rate):
            im = clip!.at(start + t * rate)
            let w = im.extent.width, h = im.extent.height, b = s.b ?? s.a
            var hit = 1.0
            if case .clip("7597", _, _) = s.src, t > 1.99 { hit = 1 + 0.05 * exp(-(t - 1.99) * 8) }
            if case .clip("7589", _, _) = s.src, t > 0.25 { hit = 1 + 0.05 * exp(-(t - 0.25) * 9) }
            let z = (s.a.z + (b.z - s.a.z) * e) * punch * hit * H / h
            let vw = W / z / w / 2, vh = H / z / h / 2
            let x = min(max(s.a.x + (b.x - s.a.x) * e, vw), 1 - vw), y = min(max(s.a.y + (b.y - s.a.y) * e, vh), 1 - vh)
            look.setValue(im, forKey: kCIInputImageKey)
            var graded = look.outputImage!
            if case .clip("7588", _, _) = s.src {   // skin is as red as the button here, so colour only the button
                grey.setValue(im, forKey: kCIInputImageKey)
                let spot = CIFilter(name: "CIRadialGradient", parameters: ["inputCenter": CIVector(x: 0.485 * w, y: 0.295 * h), "inputRadius0": 135, "inputRadius1": 165, "inputColor0": CIColor.white, "inputColor1": CIColor.black])!.outputImage!.cropped(to: im.extent)
                graded = graded.applyingFilter("CIBlendWithMask", parameters: [kCIInputBackgroundImageKey: grey.outputImage!, kCIInputMaskImageKey: spot])
            }
            im = graded.samplingLinear().transformed(by: CGAffineTransform(a: z, b: 0, c: 0, d: z, tx: W / 2 - x * w * z, ty: H / 2 - (1 - y) * h * z))
            if z > 1.3 { im = im.applyingFilter("CISharpenLuminance", parameters: ["inputSharpness": 0.4]) }
        case .game(_, let first):
            let size = Int(W * H), o = (first + i) * size
            im = CIImage(bitmapData: raw!.subdata(in: o..<o + size), bytesPerRow: Int(W), size: CGSize(width: W, height: H), format: .L8, colorSpace: nil)
            im = im.transformed(by: CGAffineTransform(a: punch, b: 0, c: 0, d: punch, tx: W / 2 * (1 - punch), ty: H / 2 * (1 - punch)))
        case .black: im = CIImage(color: .black)
        }
        im = im.composited(over: blackness).cropped(to: full)
        if let mask { im = blend(im, blackness, mask) }
        if t < s.dissolve { let k = t / s.dissolve; im = blend(im, previous, cells { x, y in grain(x + 500, y) < k }) }
        last = im
        let now = s.at + t
        for l in titles where now >= l.from && now < l.to {
            let k = (now - l.from) / 0.3
            im = (k < 1 ? blend(l.image, clear, cells { x, y in grain(x + 900, y) < k }) : l.image).composited(over: im)
            last = im
        }
        for (c, l) in zip(captions, labels) where now >= c.from && now < c.to {
            let k = 1 - pow(1 - min(1, (now - c.from) / 0.18), 3)
            im = l.transformed(by: CGAffineTransform(a: 0.9 + 0.1 * k, b: 0, c: 0, d: 0.9 + 0.1 * k, tx: W / 2 * 0.1 * (1 - k), ty: c.y * 0.1 * (1 - k)))
                .applyingFilter("CIColorMatrix", parameters: ["inputAVector": CIVector(x: 0, y: 0, z: 0, w: k)]).composited(over: im)
        }
        im = im.composited(over: CIImage(color: .black)).cropped(to: full)
        var pb: CVPixelBuffer?; CVPixelBufferPoolCreatePixelBuffer(nil, ad.pixelBufferPool!, &pb)
        ctx.render(im, to: pb!, bounds: full, colorSpace: nil)
        while !vin.isReadyForMoreMediaData { usleep(2000) }
        if i == Int((s.len * Double(fps)).rounded()) - 1 { previous = CIImage(cgImage: ctx.createCGImage(last, from: full)!, options: [.colorSpace: NSNull()]) }
        ad.append(pb!, withPresentationTime: CMTime(value: CMTimeValue(n), timescale: CMTimeScale(fps))); n += 1
    } }
}
vin.markAsFinished(); done.wait()
let fin = DispatchSemaphore(value: 0); writer.finishWriting { fin.signal() }; fin.wait()
print(writer.status == .completed ? "ok \(n) frames" : "failed \(String(describing: writer.error))")

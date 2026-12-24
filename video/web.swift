// Makes the website's copy of the video: web <void.mp4> <out.mp4> <poster.jpg>
import AVFoundation
import AppKit
let a = CommandLine.arguments.dropFirst().map { URL(fileURLWithPath: $0) }
let asset = AVURLAsset(url: a[0]), out = a[1]
try? FileManager.default.removeItem(at: out)
let reader = try! AVAssetReader(asset: asset), writer = try! AVAssetWriter(outputURL: out, fileType: .mp4)
writer.shouldOptimizeForNetworkUse = true   // starts before it is fully loaded
let picture = AVAssetReaderTrackOutput(track: asset.tracks(withMediaType: .video)[0], outputSettings: [
    kCVPixelBufferPixelFormatTypeKey as String: kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange, kCVPixelBufferWidthKey as String: 720, kCVPixelBufferHeightKey as String: 1280])
let sound = AVAssetReaderTrackOutput(track: asset.tracks(withMediaType: .audio)[0], outputSettings: [AVFormatIDKey: kAudioFormatLinearPCM])
let video = AVAssetWriterInput(mediaType: .video, outputSettings: [AVVideoCodecKey: AVVideoCodecType.h264, AVVideoWidthKey: 720, AVVideoHeightKey: 1280,
    AVVideoCompressionPropertiesKey: [AVVideoAverageBitRateKey: 2_500_000, AVVideoProfileLevelKey: AVVideoProfileLevelH264HighAutoLevel, AVVideoExpectedSourceFrameRateKey: 60, AVVideoMaxKeyFrameIntervalKey: 240]])
let audio = AVAssetWriterInput(mediaType: .audio, outputSettings: [AVFormatIDKey: kAudioFormatMPEG4AAC, AVSampleRateKey: 48000, AVNumberOfChannelsKey: 2, AVEncoderBitRateKey: 128000])
let pairs = [(picture, video), (sound, audio)], group = DispatchGroup()
for (o, i) in pairs { reader.add(o); writer.add(i) }
reader.startReading(); writer.startWriting(); writer.startSession(atSourceTime: .zero)
for (n, (o, i)) in pairs.enumerated() {
    group.enter()
    i.requestMediaDataWhenReady(on: DispatchQueue(label: "track\(n)")) {
        while i.isReadyForMoreMediaData {
            guard let b = o.copyNextSampleBuffer() else { i.markAsFinished(); group.leave(); return }
            i.append(b)
        }
    }
}
group.wait()
let end = DispatchSemaphore(value: 0); writer.finishWriting { end.signal() }; end.wait()
precondition(writer.status == .completed, "\(String(describing: writer.error))")
let still = AVAssetImageGenerator(asset: asset)
still.requestedTimeToleranceBefore = .zero; still.requestedTimeToleranceAfter = .zero; still.maximumSize = CGSize(width: 720, height: 1280)
let frame = try! still.copyCGImage(at: CMTime(seconds: 7.25, preferredTimescale: 600), actualTime: nil)
try! NSBitmapImageRep(cgImage: frame).representation(using: .jpeg, properties: [.compressionFactor: 0.7])!.write(to: a[2])

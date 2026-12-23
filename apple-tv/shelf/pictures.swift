// The pictures for the game's shortcuts on the Apple TV's home screen (Top Shelf): swift pictures.swift [folder for them]
// The game draws them itself, from your own discs, without a window or sound. They are parts of the game: never commit them.
// It needs ./scorpion, the game for the Mac; apple-tv/build.sh makes that and runs this.
import CoreImage
import Foundation

struct Shot {
    let name: String, tick: Int, options: [String]
    let part: (x: Double, y: Double, width: Double)     // of the picture, 0 to 1 from the top left; its height follows, as all are 16:9
    var stops = 0.0                                     // brighter by so many: some places are dark on a home screen
}
let shots = [
    Shot(name: "arcade", tick: 546, options: ["--mode", "arcade", "--input", "250:3,254:-,330:3,334:-,410:3,414:-"], part: (0.33, 0.05, 0.60), stops: 0.7),
    Shot(name: "versus", tick: 420, options: ["--fight", "SCORPION", "SUB-ZERO", "--arena", "data/dragonmountain.ssf"], part: (0.17, 0.21, 0.66), stops: 0.5),
    Shot(name: "konquest", tick: 800, options: ["--screen", "12"], part: (0.01, 0.175, 0.64), stops: 0.4),
    Shot(name: "chess", tick: 900, options: ["--screen", "8"], part: (0.16, 0.10, 0.70), stops: 0.3),
    Shot(name: "puzzle", tick: 1680, options: ["--screen", "9", "--input", "any22"], part: (0.03, 0.05, 0.94), stops: 1.0),
    Shot(name: "krypt", tick: 420, options: ["--screen", "11"], part: (0.30, 0.22, 0.60), stops: 1.6),
]
let width = 1680.0, height = 945.0      // as large as the home screen shows them on a 4K television

let here = URL(fileURLWithPath: #filePath).standardizedFileURL.absoluteURL.deletingLastPathComponent(), root = here.deletingLastPathComponent().deletingLastPathComponent()
let to = CommandLine.arguments.count > 1 ? URL(fileURLWithPath: CommandLine.arguments[1]) : here.appendingPathComponent("pictures")
let work = FileManager.default.temporaryDirectory.appendingPathComponent("mkd-shelf-\(ProcessInfo.processInfo.processIdentifier)")
try FileManager.default.createDirectory(at: work, withIntermediateDirectories: true)
try FileManager.default.createDirectory(at: to, withIntermediateDirectories: true)
defer { try? FileManager.default.removeItem(at: work) }

func draw(_ s: Shot) throws -> Process {
    let p = Process()
    p.executableURL = root.appendingPathComponent("scorpion"); p.currentDirectoryURL = root
    p.arguments = s.options + ["--size", "3840x2160", "--run", "\(s.tick)", "--draw-from", "\(s.tick - 30)", "--shot", work.appendingPathComponent(s.name + ".png").path]
    p.environment = ["SDL_AUDIODRIVER": "dummy", "PATH": "/usr/bin:/bin"]
    p.standardOutput = FileHandle.nullDevice; p.standardError = FileHandle.nullDevice
    try p.run(); return p
}
for pair in stride(from: 0, to: shots.count, by: 3).map({ shots[$0..<min($0 + 3, shots.count)] }) {
    let running = try pair.map(draw); running.forEach { $0.waitUntilExit() }
}
let context = CIContext(), space = CGColorSpace(name: CGColorSpace.sRGB)!
for s in shots {
    guard var image = CIImage(contentsOf: work.appendingPathComponent(s.name + ".png")) else { print("no picture for \(s.name)"); exit(1) }
    let w = image.extent.width, h = image.extent.height, scale = width / (s.part.width * w)
    let box = CGRect(x: s.part.x * w, y: h - s.part.y * h - s.part.width * h, width: s.part.width * w, height: s.part.width * h)
    image = image.cropped(to: box).transformed(by: .init(translationX: -box.minX, y: -box.minY))
    image = image.clampedToExtent().applyingFilter("CILanczosScaleTransform", parameters: ["inputScale": scale]).applyingFilter("CIExposureAdjust", parameters: ["inputEV": s.stops])
    image = image.composited(over: CIImage.black).cropped(to: CGRect(x: 0, y: 0, width: width, height: height))
    try context.writeJPEGRepresentation(of: image, to: to.appendingPathComponent(s.name + ".jpg"), colorSpace: space, options: [kCGImageDestinationLossyCompressionQuality as CIImageRepresentationOption: 0.92])
}
print("made \(shots.count) pictures in \(to.path)")

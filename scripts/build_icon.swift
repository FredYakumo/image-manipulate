import AppKit
import CoreGraphics
import Foundation

guard CommandLine.arguments.count >= 3 else {
    fputs("Usage: swift scripts/build_icon.swift <input-image> <output-png>\n", stderr)
    exit(1)
}

let inputPath = CommandLine.arguments[1]
let outputPath = CommandLine.arguments[2]

guard let nsImage = NSImage(contentsOfFile: inputPath),
      let cgImage = nsImage.cgImage(forProposedRect: nil, context: nil, hints: nil) else {
    fputs("Failed to load input image: \(inputPath)\n", stderr)
    exit(1)
}

let srcW = cgImage.width
let srcH = cgImage.height

// Render source image into known RGBA8 buffer for bounding-box detection
let colorSpace = CGColorSpaceCreateDeviceRGB()
let bytesPerPixel = 4
let bytesPerRow = srcW * bytesPerPixel
var pixels = [UInt8](repeating: 0, count: srcH * bytesPerRow)

guard let readCtx = CGContext(
    data: &pixels,
    width: srcW,
    height: srcH,
    bitsPerComponent: 8,
    bytesPerRow: bytesPerRow,
    space: colorSpace,
    bitmapInfo: CGImageAlphaInfo.premultipliedLast.rawValue
) else {
    fputs("Failed to create read context\n", stderr)
    exit(1)
}

readCtx.draw(cgImage, in: CGRect(x: 0, y: 0, width: srcW, height: srcH))

// Find tight bounding box of the dark icon silhouette (ignoring white bg and soft outer shadow)
var minX = srcW
var minY = srcH
var maxX = 0
var maxY = 0

for y in 0..<srcH {
    for x in 0..<srcW {
        let idx = y * bytesPerRow + x * bytesPerPixel
        let r = Int(pixels[idx])
        let g = Int(pixels[idx + 1])
        let b = Int(pixels[idx + 2])
        let lum = (r * 299 + g * 587 + b * 114) / 1000
        if lum < 180 {
            if x < minX { minX = x }
            if x > maxX { maxX = x }
            if y < minY { minY = y }
            if y > maxY { maxY = y }
        }
    }
}

guard maxX > minX, maxY > minY else {
    fputs("Failed to detect icon bounds\n", stderr)
    exit(1)
}

// Inset slightly (3px) to trim any white anti-aliasing fringe from the original JPEG edge
let inset = 3
let cropX = max(0, minX + inset)
let cropY = max(0, minY + inset)
let cropW = min(srcW - cropX, (maxX - minX + 1) - inset * 2)
let cropH = min(srcH - cropY, (maxY - minY + 1) - inset * 2)

// Create crop CGRect in CoreGraphics (same top-left orientation as pixel buffer)
guard let cropped = cgImage.cropping(to: CGRect(x: cropX, y: cropY, width: cropW, height: cropH)) else {
    fputs("Failed to crop icon\n", stderr)
    exit(1)
}

// Render onto 1024x1024 transparent canvas following macOS HIG icon grid (824x824 inner box)
let outSize = 1024
let innerSize: CGFloat = 824
let margin = (CGFloat(outSize) - innerSize) / 2.0
let drawRect = CGRect(x: margin, y: margin, width: innerSize, height: innerSize)
let cornerRadius = innerSize * 0.2237

guard let outCtx = CGContext(
    data: nil,
    width: outSize,
    height: outSize,
    bitsPerComponent: 8,
    bytesPerRow: outSize * 4,
    space: colorSpace,
    bitmapInfo: CGImageAlphaInfo.premultipliedLast.rawValue
) else {
    fputs("Failed to create output context\n", stderr)
    exit(1)
}

outCtx.clear(CGRect(x: 0, y: 0, width: outSize, height: outSize))
outCtx.interpolationQuality = .high

// Continuous-curvature rounded rectangle mask (removes white corners completely)
let path = CGPath(roundedRect: drawRect, cornerWidth: cornerRadius, cornerHeight: cornerRadius, transform: nil)
outCtx.addPath(path)
outCtx.clip()
outCtx.draw(cropped, in: drawRect)

guard let resultImage = outCtx.makeImage() else {
    fputs("Failed to create final image\n", stderr)
    exit(1)
}

let rep = NSBitmapImageRep(cgImage: resultImage)
guard let pngData = rep.representation(using: .png, properties: [:]) else {
    fputs("Failed to encode PNG\n", stderr)
    exit(1)
}

let outURL = URL(fileURLWithPath: outputPath)
try FileManager.default.createDirectory(at: outURL.deletingLastPathComponent(), withIntermediateDirectories: true)
try pngData.write(to: outURL)
print("Generated clean transparent icon: \(outputPath) (crop: \(cropW)x\(cropH) -> \(Int(innerSize))x\(Int(innerSize)) on \(outSize)x\(outSize))")

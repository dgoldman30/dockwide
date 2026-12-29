// SPDX-License-Identifier: LGPL-2.1-or-later
// Menu bar switch. Idle and hidden unless an external display is connected through a supported dock.
import AppKit

final class App: NSObject, NSApplicationDelegate, NSMenuDelegate {
    let folder = Bundle.main.executableURL!.deletingLastPathComponent()
    let work = DispatchQueue(label: "dockwide")   // hub commands run here, one at a time
    var item: NSStatusItem?
    var pending: DispatchWorkItem?
    var timer: Timer?
    var monitors = 0          // monitors on the supported dock (0 = no dock)
    var handled = -1          // monitor count already dealt with
    var misses = 0            // checks in a row that found no supported dock
    var busy = false
    var vendor: UInt32 = 0, product: UInt32 = 0

    var enabledFile: String { folder.appendingPathComponent("enabled").path }
    var enabled: Bool { FileManager.default.fileExists(atPath: enabledFile) }

    @discardableResult
    func run(_ tool: String, _ args: String...) -> (ok: Bool, out: String) {
        let p = Process(), pipe = Pipe()
        p.executableURL = folder.appendingPathComponent(tool)
        p.arguments = args
        p.currentDirectoryURL = folder
        p.standardOutput = pipe
        p.environment = ["PATH": "/usr/bin:/bin:/usr/sbin:/sbin", "HOME": NSHomeDirectory()]
        do { try p.run() } catch { return (false, "\(error)") }
        let data = pipe.fileHandleForReading.readDataToEndOfFile()
        p.waitUntilExit()
        return (p.terminationStatus == 0, String(decoding: data, as: UTF8.self).trimmingCharacters(in: .whitespacesAndNewlines))
    }

    func externals() -> [CGDirectDisplayID] {
        var ids = [CGDirectDisplayID](repeating: 0, count: 8), n: UInt32 = 0
        CGGetOnlineDisplayList(8, &ids, &n)
        return ids.prefix(Int(n)).filter { CGDisplayIsBuiltin($0) == 0 }
    }

    func applicationDidFinishLaunching(_: Notification) {
        let ids = ((try? String(contentsOf: folder.appendingPathComponent("monitor"), encoding: .utf8)) ?? "")
            .split(whereSeparator: \.isWhitespace).compactMap { UInt32($0, radix: 16) }
        if ids.count == 2 { (vendor, product) = (ids[0], ids[1]) }
        CGDisplayRegisterReconfigurationCallback({ _, flags, ctx in
            guard flags.contains(.addFlag) || flags.contains(.removeFlag) else { return }
            let app = Unmanaged<App>.fromOpaque(ctx!).takeUnretainedValue()
            DispatchQueue.main.async { app.changed() }
        }, Unmanaged.passUnretained(self).toOpaque())
        NSWorkspace.shared.notificationCenter.addObserver(self, selector: #selector(changed), name: NSWorkspace.didWakeNotification, object: nil)
        changed()
    }

    /// A display came or went, or the Mac woke up: look again once things settle.
    @objc func changed() {
        handled = -1
        misses = 0
        pending?.cancel()
        let job = DispatchWorkItem { [weak self] in self?.check() }
        pending = job
        DispatchQueue.main.asyncAfter(deadline: .now() + 4, execute: job)
    }

    func check() {
        let ext = externals()
        guard !ext.isEmpty else { return show(0) }          // nothing connected: hide and stop checking
        guard !busy, !ext.contains(where: { CGDisplayIsAsleep($0) != 0 }) else { return watch() }
        busy = true
        work.async {
            let r = self.run("docksplit", "sinks")
            let count = r.ok ? Int(r.out) ?? 0 : 0
            DispatchQueue.main.async { self.found(count, ext) }
        }
    }

    func found(_ count: Int, _ ext: [CGDirectDisplayID]) {
        if count == 0 {
            // The dock can take a while to answer after a replug or wake, so try a few times before going idle.
            misses += 1
            if misses < 4 { busy = false; return watch() }
            handled = -1
            show(0)
            // Different dock or cable: make sure our monitor isn't stuck on the wide picture.
            let stuck = ext.contains { CGDisplayVendorNumber($0) == vendor && CGDisplayModelNumber($0) == product && CGDisplayPixelsWide($0) == 3840 }
            return stuck ? perform("dockwide", "normal") : (busy = false)
        }
        misses = 0
        let settled = count == monitors                     // same answer twice in a row
        show(count)
        guard settled, handled != count else { busy = false; return }
        handled = count
        if count == 2, enabled { perform("dockwide", "auto") }
        else if count == 1 { perform("dockwide", "normal") }
        else { busy = false }
    }

    func perform(_ tool: String, _ arg: String) {
        busy = true
        refresh()
        work.async {
            let r = self.run(tool, arg)
            if !r.out.isEmpty { print(r.out); fflush(stdout) }
            DispatchQueue.main.async { self.busy = false; self.refresh() }
        }
    }

    /// Light check for a second monitor, only while the supported dock (or a sleeping display) is present.
    func watch() {
        guard timer == nil else { return }
        timer = Timer.scheduledTimer(withTimeInterval: 5, repeats: true) { [weak self] _ in self?.check() }
    }

    func show(_ count: Int) {
        monitors = count
        guard count > 0 else {
            timer?.invalidate(); timer = nil
            if let i = item { NSStatusBar.system.removeStatusItem(i); item = nil }
            return
        }
        watch()
        if item == nil {
            item = NSStatusBar.system.statusItem(withLength: NSStatusItem.squareLength)
            let menu = NSMenu()
            menu.delegate = self
            menu.autoenablesItems = false
            item!.menu = menu
        }
        refresh()
    }

    func refresh() {
        let on = enabled && monitors == 2
        item?.button?.image = NSImage(systemSymbolName: on ? "rectangle.split.2x1.fill" : "rectangle.split.2x1", accessibilityDescription: on ? "dockwide on" : "dockwide off")
        item?.button?.appearsDisabled = busy
    }

    func menuNeedsUpdate(_ menu: NSMenu) {
        menu.removeAllItems()
        let toggle = menu.addItem(withTitle: "Split Across Both Monitors", action: #selector(flip), keyEquivalent: "")
        toggle.target = self
        toggle.state = enabled ? .on : .off
        toggle.isEnabled = !busy
        let info = menu.addItem(withTitle: busy ? "Switching…" : monitors == 2 ? "2 monitors on the dock" : "Connect a second monitor to the dock", action: nil, keyEquivalent: "")
        info.isEnabled = false
        menu.addItem(.separator())
        menu.addItem(withTitle: "Quit dockwide", action: #selector(NSApplication.terminate(_:)), keyEquivalent: "q")
    }

    @objc func flip() {
        let turnOn = !enabled
        if turnOn { FileManager.default.createFile(atPath: enabledFile, contents: nil) } else { try? FileManager.default.removeItem(atPath: enabledFile) }
        handled = monitors
        if turnOn { if monitors == 2 { perform("dockwide", "on") } else { refresh() } } else { perform("dockwide", "off") }
    }
}

let app = NSApplication.shared
let delegate = App()
app.delegate = delegate
app.setActivationPolicy(.accessory)
app.run()

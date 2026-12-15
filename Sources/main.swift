// GaiaVoyage — app d'essai : même rendu que l'économiseur, toujours en plein écran (jusqu'à Q, Cmd-Q ou Échap).
// Touches : H ou ? affiche l'aide (toutes les touches, dans la langue choisie ; voir VueGaia.swift).
import AppKit
import Metal

// Fenêtre sans bord, de la taille de l'écran. Sans bord, une fenêtre refuse d'ordinaire le clavier : on l'autorise.
final class FenetreEcran: NSWindow {
    override var canBecomeKey: Bool { true }
    override var canBecomeMain: Bool { true }
}

final class Delegue: NSObject, NSApplicationDelegate {
    var fenetre: NSWindow!
    var suivi: FenetreTournage?

    func applicationDidFinishLaunching(_ n: Notification) {
        let menu = NSMenu(), item = NSMenuItem(), sous = NSMenu()
        sous.addItem(withTitle: "Quitter GaiaVoyage", action: #selector(NSApplication.terminate(_:)), keyEquivalent: "q")
        item.submenu = sous; menu.addItem(item); NSApp.mainMenu = menu     // Cmd-Q, même barre des menus cachée

        // 0.20 : videos.txt dans le dossier de GaiaVoyage : tournage des vidéos (Tournage.swift), tant qu'il en reste à
        // faire ; sinon, l'app habituelle
        let dossier = Bundle.main.bundleURL.deletingLastPathComponent()
        let u = dossier.appendingPathComponent("videos.txt")
        if FileManager.default.fileExists(atPath: u.path) {
            let res = Ressources(paquet: .main, dossier: dossier)
            if let r = try? Rendu(device: MTLCreateSystemDefaultDevice(), format: .bgra8Unorm, ressources: res, apercu: false) {
                let t = Tournage(fichier: u, rendu: r, ressources: res)
                if !t.plan.aFaire().isEmpty || !t.plan.erreurs.isEmpty {
                    let f = FenetreTournage(tournage: t)
                    suivi = f
                    f.demarrer()
                    if #available(macOS 14.0, *) { NSApp.activate() } else { NSApp.activate(ignoringOtherApps: true) }
                    return
                }
            }
        }

        let ecran = NSScreen.main ?? NSScreen.screens[0]
        fenetre = FenetreEcran(contentRect: ecran.frame, styleMask: [.borderless], backing: .buffered, defer: false)
        fenetre.backgroundColor = .black
        fenetre.hasShadow = false
        // réglages et destinations : lus d'abord dans le dossier qui contient l'app (le dossier du projet)
        let res = Ressources(paquet: .main, dossier: Bundle.main.bundleURL.deletingLastPathComponent())
        let vue = VueGaia(frame: NSRect(origin: .zero, size: ecran.frame.size), ressources: res, apercu: false)
        vue.autoresizingMask = [.width, .height]
        fenetre.contentView = vue
        fenetre.setFrame(ecran.frame, display: true)
        fenetre.makeKeyAndOrderFront(nil)
        fenetre.makeFirstResponder(vue)
        if #available(macOS 14.0, *) { NSApp.activate() } else { NSApp.activate(ignoringOtherApps: true) }   // macOS 12-13 : ancienne forme
        pleinEcran()
        if let e = vue.erreur {
            let a = NSAlert()
            a.messageText = "GaiaVoyage ne peut pas démarrer"
            a.informativeText = e
            a.runModal()
            NSApp.terminate(nil)
        }
    }

    // Barre des menus et Dock cachés tant que l'app est au premier plan ; pointeur caché jusqu'au prochain mouvement.
    private func pleinEcran() {
        guard NSApp.isActive else { return }                  // repris dans applicationDidBecomeActive
        NSApp.presentationOptions = [.hideDock, .hideMenuBar]
        NSCursor.setHiddenUntilMouseMoves(true)
    }

    func applicationDidBecomeActive(_ n: Notification) { if suivi == nil { pleinEcran() } }   // tournage : fenêtre normale
    func applicationShouldTerminateAfterLastWindowClosed(_ s: NSApplication) -> Bool { true }
}

// 0.20 : tournage sans fenêtre (essais sur les machines de GitHub) : GaiaVoyage --tournage chemin/videos.txt [--format n]
// [--verifier : le plan et la durée des parcours, sans calcul d'image]
// (réglages et destinations lus d'abord dans le dossier de videos.txt ; journal à côté)
let arguments = CommandLine.arguments
if let i = arguments.firstIndex(of: "--tournage"), i + 1 < arguments.count {
    let u = URL(fileURLWithPath: arguments[i + 1])
    let res = Ressources(paquet: .main, dossier: u.deletingLastPathComponent())
    guard let dev = MTLCreateSystemDefaultDevice() else { print("Metal indisponible"); exit(3) }
    print("GaiaVoyage : tournage sans fenêtre, processeur graphique : \(dev.name)")
    do {
        let r = try Rendu(device: dev, format: .bgra8Unorm, ressources: res, apercu: false)
        let t = Tournage(fichier: u, rendu: r, ressources: res)
        if let j = arguments.firstIndex(of: "--format"), j + 1 < arguments.count { t.formatSortie = min(max(Int(arguments[j + 1]) ?? 0, 0), 2) }
        if arguments.contains("--verifier") {                // le plan lu et la durée des parcours, sans rien calculer
            for l in t.resume() { print(l) }
            exit(t.plan.erreurs.isEmpty ? 0 : 1)
        }
        for e in t.plan.erreurs { print("ERREUR " + e) }
        t.preparerBandeaux()
        let ok = t.executer(progres: { print($0.replacingOccurrences(of: "\n", with: " | ")); fflush(stdout) }, apercu: { _ in })
        exit(ok ? 0 : 1)
    } catch {
        print("GaiaVoyage : \(error)")
        exit(4)
    }
}

let app = NSApplication.shared
app.setActivationPolicy(.regular)
let delegue = Delegue()
app.delegate = delegue
app.run()

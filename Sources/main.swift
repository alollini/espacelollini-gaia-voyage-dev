// GaiaVoyage — app d'essai : même rendu que l'économiseur, toujours en plein écran (jusqu'à Q, Cmd-Q ou Échap).
// Touches (0.9) : H ou ? aide ; S, N, T étoile nommée, nébuleuse ou amas, trou noir suivant ; V traversée ;
// R nouveau parcours ; flèches haut et bas luminosité ; Q quitter (voir VueGaia.swift).
import AppKit

// Fenêtre sans bord, de la taille de l'écran. Sans bord, une fenêtre refuse d'ordinaire le clavier : on l'autorise.
final class FenetreEcran: NSWindow {
    override var canBecomeKey: Bool { true }
    override var canBecomeMain: Bool { true }
}

final class Delegue: NSObject, NSApplicationDelegate {
    var fenetre: NSWindow!

    func applicationDidFinishLaunching(_ n: Notification) {
        let menu = NSMenu(), item = NSMenuItem(), sous = NSMenu()
        sous.addItem(withTitle: "Quitter GaiaVoyage", action: #selector(NSApplication.terminate(_:)), keyEquivalent: "q")
        item.submenu = sous; menu.addItem(item); NSApp.mainMenu = menu     // Cmd-Q, même barre des menus cachée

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

    func applicationDidBecomeActive(_ n: Notification) { pleinEcran() }
    func applicationShouldTerminateAfterLastWindowClosed(_ s: NSApplication) -> Bool { true }
}

let app = NSApplication.shared
app.setActivationPolicy(.regular)
let delegue = Delegue()
app.delegate = delegue
app.run()

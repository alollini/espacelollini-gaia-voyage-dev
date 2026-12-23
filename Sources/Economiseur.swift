// GaiaVoyage — l'économiseur d'écran (.saver), chargé par macOS dans le processus legacyScreenSaver.
//
// Contournements connus des défauts de legacyScreenSaver (Sonoma, Sequoia, Tahoe) :
//  - stopAnimation n'est plus appelé quand l'économiseur s'arrête : on écoute la notification
//    « com.apple.screensaver.willstop » et on quitte le processus (sinon il continue d'occuper le GPU) ;
//  - à chaque démarrage, macOS crée une nouvelle vue sans détruire l'ancienne : on arrête l'ancienne ;
//  - animateOneFrame n'est pas fiable : la vue Metal a sa propre horloge (30 i/s, réglable) ;
//  - 0.6 : la vignette des Réglages Système n'est plus qu'une image fixe (apercu.jpg). En 0.5, elle faisait tourner
//    le rendu complet tant que l'économiseur était choisi, même sans être actif : tout le Mac tombait à 4 i/s.
import ScreenSaver
import MetalKit

@objc(GaiaVoyageView)
final class GaiaVoyageView: ScreenSaverView {
    private var vue: VueGaia?
    private var fixe: NSView?            // la vignette : une image fixe
    private var arretee = false
    private var pret = false             // vrai une fois la vue d'Apple créée (isPreview n'est sûr qu'après)
    private static var active: GaiaVoyageView?

    override init?(frame: NSRect, isPreview: Bool) {
        super.init(frame: frame, isPreview: isPreview)
        animationTimeInterval = 1.0
        pret = true
        choisir()
    }
    required init?(coder: NSCoder) { super.init(coder: coder) }

    // Vignette (image fixe) ou voyage ? r26 : sous Catalina, isPreview est toujours vrai (défaut connu de macOS 10.15) :
    // on se fie aussi à la taille, la vignette des Préférences étant petite. r28 : la taille est regardée de nouveau à
    // chaque changement (vue agrandie, vue posée dans sa fenêtre) : une vue créée petite puis agrandie restait fixe.
    private func choisir() {
        if !pret || arretee || vue != nil { return }
        // Bundle(for:) et non Bundle.main : Bundle.main serait celui de legacyScreenSaver
        let paquet = Bundle(for: GaiaVoyageView.self)
        let version = paquet.infoDictionary?["CFBundleShortVersionString"] as? String ?? "?"
        let taille = window?.frame.size ?? bounds.size
        if isPreview && max(bounds.width, taille.width) <= 640 && max(bounds.height, taille.height) <= 480 {
            if fixe == nil { montrerImage(paquet, "r" + version) }
            return
        }
        fixe?.removeFromSuperview()
        fixe = nil
        NSLog("GaiaVoyage r%@ : économiseur, %.0f x %.0f", version, bounds.width, bounds.height)
        let v = VueGaia(frame: bounds, ressources: Ressources(paquet: paquet, dossier: nil), apercu: false)
        v.autoresizingMask = [.width, .height]
        addSubview(v)
        vue = v
        GaiaVoyageView.active?.arreter()
        GaiaVoyageView.active = self
        DistributedNotificationCenter.default().addObserver(
            self, selector: #selector(seraArrete(_:)),
            name: NSNotification.Name("com.apple.screensaver.willstop"), object: nil)
    }

    // vignette : ni Metal, ni données chargées ; r28 : le numéro de version, pour savoir laquelle est installée
    private func montrerImage(_ paquet: Bundle, _ version: String) {
        let fond = NSView(frame: bounds)
        let calque = CALayer()       // calque fourni par nous : AppKit ne dessine jamais par-dessus
        calque.backgroundColor = CGColor(gray: 0, alpha: 1)
        if let u = paquet.url(forResource: "apercu", withExtension: "jpg"), let im = NSImage(contentsOf: u) {
            calque.contents = im
            calque.contentsGravity = .resizeAspectFill
            calque.masksToBounds = true
        }
        let t = CATextLayer()
        t.string = "GaiaVoyage " + version
        t.fontSize = 11
        t.foregroundColor = CGColor(gray: 1, alpha: 0.8)
        t.contentsScale = 2
        t.frame = CGRect(x: 8, y: 5, width: 160, height: 15)
        calque.addSublayer(t)
        fond.layer = calque
        fond.wantsLayer = true
        fond.autoresizingMask = [.width, .height]
        addSubview(fond)
        fixe = fond
    }

    override func setFrameSize(_ n: NSSize) { super.setFrameSize(n); choisir() }
    override func viewDidMoveToWindow() { super.viewDidMoveToWindow(); if window != nil { choisir() } }

    private func arreter() {
        arretee = true
        vue?.isPaused = true
        vue?.removeFromSuperview()
        vue = nil
    }

    @objc private func seraArrete(_ n: Notification) {
        if vue != nil { exit(0) }        // libère le GPU immédiatement ; macOS relancera le processus
    }

    override func startAnimation() { super.startAnimation(); choisir(); vue?.isPaused = (vue?.rendu == nil) }
    override func stopAnimation() { super.stopAnimation(); vue?.isPaused = true }
    override func animateOneFrame() {}
    override var hasConfigureSheet: Bool { false }
    override var configureSheet: NSWindow? { nil }
}

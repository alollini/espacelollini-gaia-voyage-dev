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
    private var vignette = false
    private static var active: GaiaVoyageView?

    override init?(frame: NSRect, isPreview: Bool) {
        super.init(frame: frame, isPreview: isPreview)
        animationTimeInterval = 1.0
        // Bundle(for:) et non Bundle.main : Bundle.main serait celui de legacyScreenSaver
        let paquet = Bundle(for: GaiaVoyageView.self)
        // r26 : sous Catalina, isPreview est toujours vrai (défaut connu de macOS 10.15) : l'économiseur ne montrait
        // que l'image fixe. La vignette des Préférences est petite : on se fie aussi à la taille.
        vignette = isPreview && frame.width <= 640 && frame.height <= 480
        if vignette {                    // vignette : une image fixe, ni Metal, ni données chargées
            let fond = NSView(frame: bounds)
            let calque = CALayer()       // calque fourni par nous : AppKit ne dessine jamais par-dessus
            calque.backgroundColor = CGColor(gray: 0, alpha: 1)
            if let u = paquet.url(forResource: "apercu", withExtension: "jpg"), let im = NSImage(contentsOf: u) {
                calque.contents = im
                calque.contentsGravity = .resizeAspectFill
                calque.masksToBounds = true
            }
            fond.layer = calque
            fond.wantsLayer = true
            fond.autoresizingMask = [.width, .height]
            addSubview(fond)
            return
        }
        let res = Ressources(paquet: paquet, dossier: nil)
        let v = VueGaia(frame: bounds, ressources: res, apercu: false)
        v.autoresizingMask = [.width, .height]
        addSubview(v)
        vue = v
        GaiaVoyageView.active?.arreter()
        GaiaVoyageView.active = self
        DistributedNotificationCenter.default().addObserver(
            self, selector: #selector(seraArrete(_:)),
            name: NSNotification.Name("com.apple.screensaver.willstop"), object: nil)
    }

    required init?(coder: NSCoder) { super.init(coder: coder) }

    private func arreter() {
        vue?.isPaused = true
        vue?.removeFromSuperview()
        vue = nil
    }

    @objc private func seraArrete(_ n: Notification) {
        if !vignette { exit(0) }        // libère le GPU immédiatement ; macOS relancera le processus
    }

    override func startAnimation() { super.startAnimation(); vue?.isPaused = (vue?.rendu == nil) }
    override func stopAnimation() { super.stopAnimation(); vue?.isPaused = true }
    override func animateOneFrame() {}
    override var hasConfigureSheet: Bool { false }
    override var configureSheet: NSWindow? { nil }
}

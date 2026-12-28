// GaiaVoyage — la vue Metal, utilisée telle quelle par l'app de test et par l'économiseur d'écran.
import AppKit
import MetalKit

final class VueGaia: MTKView {
    private(set) var rendu: Rendu?
    private(set) var erreur: String?
    private var annonces: Annonces?            // r26 : nom de la destination, distance : à la définition de l'écran
    private var bandeau: Bandeau?              // ligne du bas : logo de l'ESA, GAIA DR4, by EspaceLollini.com, i/s
    private var minuterie: Timer?
    private var aideVisible = false            // 0.9 : touches H ou ? (app de test) : aide et mesures, à droite
    // r39 : rien n'est calculé quand personne ne peut voir l'image : arrêt demandé par l'économiseur, écrans en veille,
    // fenêtre de l'app entièrement cachée. Tant qu'elle se voit, l'app d'essai garde l'écran allumé, comme un film
    // (l'économiseur, lui, laisse macOS éteindre l'écran).
    var arretDemande = false { didSet { if !arretDemande { ecransEnVeille = false }; majPause() } }
    private var ecransEnVeille = false, fenetreCachee = false
    private var activite: NSObjectProtocol?

    // Aide (0.10 : toutes les touches, dans la langue choisie), de haut en bas ; affichée à droite, au-dessus des
    // mesures (images/s, GPU, lignes, niveau). Les libellés sont les clés françaises de langues.txt.
    private static func aide() -> [(touche: String, quoi: String)] {
        let langue: String = Langue.t("langue suivante") + " (" + Langue.nom + ")"   // calculés à part : le
        let quitter: String = "Q  " + Langue.t("Échap")                             // compilateur va plus vite
        let l: [(touche: String, quoi: String)] = [
            ("↑", Langue.t("plus lumineux")), ("↓", Langue.t("moins lumineux")), ("L", langue),
            ("I", Langue.t("afficher ou masquer les textes")), (Langue.t("Espace"), Langue.t("pause")),
            ("→", Langue.t("étape suivante")), ("S", Langue.t("étoile suivante")),
            ("N", Langue.t("nébuleuse ou amas suivant")), ("T", Langue.t("trou noir suivant")),
            ("V", Langue.t("traversée du catalogue")), ("H  ?", Langue.t("aide")),
            ("R", Langue.t("nouveau parcours au hasard")), (quitter, Langue.t("quitter"))]
        return l
    }

    // jeu : rang du jeu de données choisi dans la fenêtre de l'app (Jeu.noms), ou nil : choix automatique
    init(frame: CGRect, ressources: Ressources, apercu: Bool, jeu: Int? = nil) {
        super.init(frame: frame, device: MTLCreateSystemDefaultDevice())
        colorPixelFormat = .bgra8Unorm          // on écrit nous-mêmes les valeurs sRGB (avec tramage)
        framebufferOnly = true
        preferredFramesPerSecond = 30
        autoResizeDrawable = false              // la définition est fixée ici (voir adapterDefinition)
        clearColor = MTLClearColor(red: 0, green: 0, blue: 0, alpha: 1)
        marquerSRGB()
        do {
            let r = try Rendu(vue: self, ressources: ressources, apercu: apercu, jeu: jeu)
            rendu = r
            delegate = r
            r.changementDefinition = { [weak self] in                 // niveau de qualité changé : après l'image
                DispatchQueue.main.async { self?.adapterDefinition(); self?.adapterCadence() }
            }
            if !apercu {                        // pas de bandeau dans la vignette des Réglages Système
                let b = Bandeau(ressources: ressources)
                addSubview(b)
                bandeau = b
                let an = Annonces(frame: .zero)
                an.wantsLayer = true
                an.alphaValue = 0
                addSubview(an)
                annonces = an
                r.surAnnonces = { [weak self] lignes, opacite in
                    guard let self = self, let an = self.annonces else { return }
                    an.montrer(lignes, corps: CGFloat(self.rendu?.reglages.tailleTexte ?? 17) * self.bounds.height / 1080,
                               opacite: CGFloat(opacite))
                }
                minuterie = Timer.scheduledTimer(withTimeInterval: 1, repeats: true) { [weak self] _ in
                    guard let self = self else { return }
                    // app de test : réglages relus dès que reglages.txt ou destinations.txt est enregistré (0.9)
                    if let rd = self.rendu, rd.estApp, rd.fichiersModifies() { self.appliquerReglages() }
                    // r26 : pointeur caché de nouveau dès que la souris ne bouge plus (il restait visible : Catalina)
                    if let rd = self.rendu, rd.estApp, NSApp.isActive, self.window?.isKeyWindow == true {
                        NSCursor.setHiddenUntilMouseMoves(true)
                    }
                    self.rendu?.ecranHz = self.rythmeEcran()
                    self.adapterCadence()
                    self.majVisibilite()
                    self.majBandeau()
                }
            }
            appliquerReglages()
            let centre = NSWorkspace.shared.notificationCenter
            centre.addObserver(self, selector: #selector(ecransEndormis(_:)), name: NSWorkspace.screensDidSleepNotification, object: nil)
            centre.addObserver(self, selector: #selector(ecransReveilles(_:)), name: NSWorkspace.screensDidWakeNotification, object: nil)
            majPause()
        } catch {
            erreur = "\(error)"
            NSLog("GaiaVoyage : %@", erreur ?? "")
            majPause()
        }
    }

    required init(coder: NSCoder) { fatalError("non utilisé") }

    deinit { minuterie?.invalidate() }

    private func majPause() {
        let p = rendu == nil || arretDemande || ecransEnVeille || fenetreCachee
        if isPaused != p { isPaused = p }
        let eveil = !p && (rendu?.estApp ?? false)
        if eveil && activite == nil {
            activite = ProcessInfo.processInfo.beginActivity(options: [.idleDisplaySleepDisabled, .userInitiated], reason: "GaiaVoyage")
        } else if !eveil, let a = activite {
            ProcessInfo.processInfo.endActivity(a)
            activite = nil
        }
    }
    @objc private func ecransEndormis(_ n: Notification) { ecransEnVeille = true; majPause() }
    @objc private func ecransReveilles(_ n: Notification) { ecransEnVeille = false; majPause() }
    @objc private func visibiliteChangee(_ n: Notification) { majVisibilite() }
    // relu chaque seconde aussi : un avis manqué (réveil des écrans, fenêtre revenue) ne fige pas l'image
    private func majVisibilite() {
        fenetreCachee = (rendu?.estApp ?? false) && !(window?.occlusionState.contains(.visible) ?? true)
        if ecransEnVeille && CGDisplayIsAsleep(CGMainDisplayID()) == 0 { ecransEnVeille = false }
        majPause()
    }

    // r39 : images par seconde que l'écran peut montrer (0 : inconnu)
    private func rythmeEcran() -> Double {
        guard let e = window?.screen ?? NSScreen.main else { return 0 }
        if #available(macOS 12.0, *) { return Double(e.maximumFramesPerSecond) }
        guard let n = e.deviceDescription[NSDeviceDescriptionKey("NSScreenNumber")] as? NSNumber,
              let m = CGDisplayCopyDisplayMode(CGDirectDisplayID(n.uint32Value)) else { return 0 }
        return m.refreshRate
    }

    // Les valeurs écrites sont des valeurs sRGB : macOS les convertit vers le profil de l'écran.
    private func marquerSRGB() { (layer as? CAMetalLayer)?.colorspace = CGColorSpace(name: CGColorSpace.sRGB) }
    override func viewDidMoveToWindow() {
        super.viewDidMoveToWindow(); marquerSRGB(); adapterDefinition()
        NotificationCenter.default.removeObserver(self, name: NSWindow.didChangeOcclusionStateNotification, object: nil)
        if let w = window {
            NotificationCenter.default.addObserver(self, selector: #selector(visibiliteChangee(_:)),
                                                   name: NSWindow.didChangeOcclusionStateNotification, object: w)
        }
        fenetreCachee = false
        rendu?.ecranHz = rythmeEcran()
        majPause()
    }

    // Rythme d'images plafonné (images_par_seconde) et définition limitée (0.8 : selon le niveau de qualité,
    // 1 080 lignes au plus par défaut, comme en 0.6) : macOS agrandit l'image en douceur jusqu'à l'écran. En 0.7,
    // le calcul à la définition de l'écran 4K donnait une image moins lumineuse (étoiles faibles sur un pixel 4 fois
    // plus petit, que la courbe « film » écrase) et coûtait 4 fois plus.
    // r40 : images par seconde voulues : selon le niveau (classe de performance) et l'écran, sauf réglage (Rendu.cadence) ;
    // MTKView prend le diviseur du rythme de l'écran le plus proche
    private func adapterCadence() {
        guard let rd = rendu else { return }
        let c = rd.cadence > 0 ? Int(rd.cadence.rounded()) : 120
        if preferredFramesPerSecond != c { preferredFramesPerSecond = c }
    }

    func appliquerReglages() {
        guard let rd = rendu else { return }
        let r = rd.reglages
        adapterCadence()
        bandeau?.isHidden = r.bandeau <= 0
        bandeau?.version = r.bandeau >= 2 ? 2 : 1          // 1 : logo de l'ESA plein ; 2 : en lignes
        rd.bandeauVisible = !(bandeau?.isHidden ?? true)
        majBandeau()
        adapterDefinition()
    }

    private func adapterDefinition() {
        let echelle = window?.backingScaleFactor ?? layer?.contentsScale ?? 2
        var l = bounds.width * echelle, h = bounds.height * echelle
        let m = CGFloat(rendu?.lignesVoulues(ecran: Int(h.rounded())) ?? 1080)
        if h > m { l *= m / h; h = m }
        let taille = CGSize(width: max(l.rounded(), 1), height: max(h.rounded(), 1))
        if drawableSize != taille { drawableSize = taille }
        // le bandeau occupe le bas de l'écran (0.9 : et l'aide au-dessus, à droite) ; ses tailles suivent la hauteur
        bandeau?.frame = NSRect(x: 0, y: 0, width: bounds.width, height: (0.40 * bounds.height).rounded(.up))
        bandeau?.hauteurEcran = bounds.height
        // annonces : en bas à gauche, au-dessus du bandeau s'il est là (0,055 E, comme dans l'image avant r26)
        let bas = (bandeau?.isHidden ?? true) ? 0 : (0.055 * bounds.height).rounded()
        annonces?.frame = NSRect(x: 0, y: bas, width: (0.75 * bounds.width).rounded(), height: (0.30 * bounds.height).rounded())
        annonces?.hauteurEcran = bounds.height
    }

    // Une fois par seconde. Économiseur (0.20) : rien après by EspaceLollini.com (le plaisir des yeux d'abord).
    // App de test : « now showing 4.0M stars from 15.2M » ; : avec l'aide (H ou ?), les mesures au bout de la ligne (images par
    // seconde, temps du GPU, lignes calculées, niveau de qualité) ; bandeau_mesures = 1 : toujours.
    private func majBandeau() {
        guard let b = bandeau, let rd = rendu, !b.isHidden else { return }
        let (e, n, f, _, _, lues) = rd.mesures()
        func un(_ x: Double) -> String {                      // un chiffre après la virgule, à la façon de la langue
            let nf = NumberFormatter(); nf.locale = Langue.locale; nf.numberStyle = .decimal
            nf.minimumFractionDigits = 1; nf.maximumFractionDigits = 1
            return nf.string(from: NSNumber(value: x)) ?? String(format: "%.1f", x)
        }
        func m(_ x: Int) -> String { Langue.t("%1 M", un(Double(x) / 1e6)) }
        // 0.20 (demande d'Alex) : économiseur : logo, GAIA DR4, by EspaceLollini.com, rien d'autre
        b.etoiles = lues > 0 && rd.estApp ? Langue.t("%1 d'étoiles affichées sur %2", m(lues), m(rd.etoilesCatalogue)) : ""
        guard rd.estApp, aideVisible || rd.reglages.bandeauMesures > 0 else { b.mesures = ""; return }
        b.mesures = Langue.t("%1 i/s · GPU %2 ms · %3 lignes · niveau %4", "\(Int(rd.imagesParSeconde.rounded()))",
                             un(e + n + f), "\(rd.lignesCalculees)", "\(rd.niveauAffiche)")
    }

    override func setFrameSize(_ n: NSSize) { super.setFrameSize(n); adapterDefinition() }
    override func viewDidChangeBackingProperties() { super.viewDidChangeBackingProperties(); adapterDefinition() }

    override var acceptsFirstResponder: Bool { true }

    private func montrerAide(_ oui: Bool) {
        aideVisible = oui && (rendu?.estApp ?? false)
        bandeau?.aide = aideVisible ? VueGaia.aide() : []
        majBandeau()
    }

    // Touches (0.10 : toutes dans l'aide, H ou ?)
    override func keyDown(with e: NSEvent) {
        NSCursor.setHiddenUntilMouseMoves(true)
        guard let r = rendu, let c = e.charactersIgnoringModifiers?.lowercased() else { super.keyDown(with: e); return }
        switch e.keyCode {
        case 124: r.passer(); return                     // flèche droite : étape suivante
        case 126: r.luminosite(+1); return               // flèche haute : plus de lumière (plus d'étoiles)
        case 125: r.luminosite(-1); return               // flèche basse : retour vers le réglage de base
        default: break
        }
        switch c {
        case "s", "n", "t": r.suivant(c)                 // étoile nommée, nébuleuse ou amas, trou noir suivant
        case "v": if r.traversee() { montrerAide(true) } // traversée du catalogue : l'aide et les mesures s'affichent
        case "r": r.recommencer(); appliquerReglages()   // réglages relus, nouveau parcours au hasard
        case "h", "?": montrerAide(!aideVisible)
        case "q", "\u{1b}": if r.estApp { NSApp.terminate(nil) }   // Q ou Échap : quitter l'app de test
        case " ": r.basculerPause()
        case "i": r.texteVisible.toggle()
        case "l": r.langueSuivante(); montrerAide(aideVisible); appliquerReglages()   // langue suivante
        default: super.keyDown(with: e)
        }
    }
}

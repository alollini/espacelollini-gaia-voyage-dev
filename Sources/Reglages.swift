// GaiaVoyage — réglages lus dans reglages.txt (lignes « nom = valeur », # pour les commentaires).
import Foundation

struct Reglages {
    // Rendu des étoiles
    var magnitudeLimite = 10.0      // magnitude apparente à peine visible (règle l'exposition)
    var gainDiffus = 100.0          // galaxies et nuages : renfort, comme une photo à longue pose
    var sigmaCoeur = 0.605          // largeur de la tache d'une étoile (px)
    var halo1Poids = 0.040, halo1Sigma = 3.6     // halos : les étoiles brillantes paraissent plus grosses
    var halo2Poids = 0.0060, halo2Sigma = 16.8
    var haloLum = 0.35              // halos renforcés selon la luminosité intrinsèque (0 = non)
    var haloLumRef = 3.0            // magnitude absolue à partir de laquelle on renforce
    var haloLumMax = 8.0            // renfort maximal
    var contraste = 1.06            // > 1 : les étoiles brillantes ressortent davantage
    var saturation = 1.6            // 1 = couleurs physiques (très pâles) ; plus = plus franches
    var rougeur = 0.5               // 0.7 : saturation en plus pour les étoiles froides (naines rouges, Bételgeuse)
    var diametreMax = 5.0           // diamètre maxi d'une étoile proche (px)
    var tailleRefAL = 3.0           // à cette distance (AL), le Soleil fait 1 px de diamètre
    var seuil = 0.001               // niveau lumineux « à peine visible » (linéaire)
    var champ = 60.0                // champ de vision horizontal (degrés)
    var luminosite = 6.0            // niveau choisi avec les flèches haut et bas (0 à 15 ; 0.10 : 6 par défaut)
    var langue = "en"               // 0.10 : en, fr, es, de, it (ordre du site), ou auto (langue du Mac) ; touche L
    // Rythme et définition
    var imagesParSeconde = 0.0      // plafond d'images par seconde ; r23 : 0 = celui du jeu de données
    var halosJeu = 1.0              // r23 : 1 = halos selon les règles du jeu de données ; 0 = toutes les étoiles
    var qualite = 0.0               // 0.8 : 0 = automatique (selon la puce, puis selon le rythme) ; 1 à 10 = niveau fixe
    var definitionMax = 1200.0      // lignes calculées au plus (0 = celles de l'écran) ; macOS agrandit jusqu'à l'écran
    var etoilesMax = 0.0            // plafond d'étoiles lues par image (0 = celui du niveau de qualité)
    var tachesMax = 2_000_000.0     // étoiles dessinées en tache complète au plus (lu au lancement)
    // Aigrettes et reflets
    var aigrettes = 0.002           // part de la lumière dans les aigrettes (0 = aucune)
    var aigrettesLongueur = 14.0    // longueur de base (px)
    var aigrettesMagnitude = 0.0    // apparaissent pour les étoiles plus brillantes que cette magnitude
    var aigrettesAngle = 45.0       // orientation (degrés)
    var saturationHalos = 1.0       // 0.13 : couleurs franches des halos des étoiles brillantes (0 = comme avant)
    var trainee = 1.0               // 0.13 : traînée anamorphique du reflet de l'étoile visitée (0 = aucune)
    var poidsEtoiles = 3.0          // 0.13 : tirage des destinations, sur une série : étoiles,
    var poidsCielProfond = 2.0      //        nébuleuses et amas,
    var poidsTrousNoirs = 1.0       //        trous noirs,
    var poidsSystemes = 1.0         //        étoiles doubles et systèmes triples (0.14)
    var reflets = 0.0084            // intensité des reflets d'objectif (0 = aucun) ; r36 : 30 % de moins (Alex)
    var refletsMagnitude = -1.5     // apparaissent pour les étoiles plus brillantes que cette magnitude
    // Complément d'étoiles faibles (surtout naines rouges) autour de la caméra
    var complement = 1.0            // densité relative (0 = désactivé)
    var complementRayonAL = 300.0   // rayon de la sphère peuplée autour de la caméra
    var complementCelluleAL = 30.0  // taille des cellules (n'influe que sur la vitesse de calcul)
    var extinctionKpc = 0.7         // absorption moyenne par la poussière (magnitudes par kpc)
    // Fond de ciel : lueur de la Voie lactée (carte de Gaia)
    var voieLactee = 25.6           // renfort de l'éclat physique (0 = ciel noir entre les étoiles ; 0.9 : un cran de moins)
    var centreGalactique = 1.0      // 0.9 : force du détail de l'image Roman du centre galactique (0 = sans)
    var voieLacteeCouleur = 0.75    // part de la couleur (0 = gris, 1 = couleurs mesurées)
    var voieLacteeDecalage = -2.0   // crans de luminosité en plus (+) ou en moins (-) pour la lueur seule
    var voieLacteeRayonAL = 35000.0 // rayon de la sphère où la lueur est peinte, autour du Soleil (parallaxe)
    var halpha = 0.10               // 0.7 : voile rouge de l'hydrogène (H-alpha), en part de l'éclat de la lueur
    // Étoiles résolues et trous noirs (0.7)
    var etoilesResolues = 1.0       // 1 = les étoiles visitées deviennent des disques (granulation, bord assombri)
    var tailleEtoiles = 1.0         // 0.12 : taille des étoiles visitées à l'arrivée (1 = Soleil à 12 % de la largeur)
    var opaciteGlobe = 0.9          // 0.16 : le globe d'une étoile visitée cache ce qui est derrière (0 = transparent,
                                    //        comme avant ; les supergéantes rouges le restent toujours)
    var globeBrule = 1.0            // r40 : globe très légèrement brûlé, liseré de fausse couleur (0 = comme avant ; 2 au plus)
    var trousNoirs = 1.0            // 1 = les 26 trous noirs de Gaia sont des destinations (0 = jamais)
    var trousNoirsStyle = 0.0       // 0 = selon la masse ; 1 = actif (disque vif) ; 2 = calme ; 3 = dormant (sans disque)
    var trousNoirsEclat = 1.0       // éclat du disque d'accrétion
    // Bandeau du bas (plein écran)
    var bandeau = 1.0               // 1 = logo de l'ESA, GAIA DR4, by EspaceLollini.com ; 0 = rien
    var bandeauMesures = 0.0        // app de test : mesures avec l'aide (H ou ?) ; 1 = toujours au bout du bandeau
    // Nébuleuses en volume
    var nebuleuses = 12.0           // renfort de l'éclat physique (0 = aucune nébuleuse)
    var nebuleusesGaz = 1.0         // r34 : 1 = gaz en taches texturées (nebules.bin) ; 0 = volumes d'avant
    var nebuleusesPas = 128.0       // pas de calcul le long de chaque rayon (qualité contre vitesse)
    // Mouvement
    var obturateur = 1.0            // durée de pose / intervalle entre images (1 = flou continu)
    var vitesseDepartAL = 0.7       // vitesse au départ et à l'arrivée (AL/s)
    var vitesseMaxAL = 275.0        // vitesse limite, jamais dépassée (AL/s)
    var acceleration = 0.46         // vitesse ≈ 0,7 + 0,46 × distance parcourue, freinée en approchant du maximum
    var dureeContemplation = 20.0   // secondes passées à tourner autour de chaque destination
    var dureeVirage = 6.0           // secondes pour se tourner vers la destination suivante
    var ralentiEtoiles = 0.25       // 0.15 : vitesse au bout de l'approche d'une étoile (× ; 1 = sans ralenti)
    var arcMax = 12.0               // 0.20 : écart maximal de la trajectoire à la ligne droite (degrés ; 0 = droite)
    var inclinaison = 0.8           // 0.20 : roulis dans les virages, en part de cet écart (0 = aucun)
    var lointains = 1.0             // 1 = autorise les voyages au-delà de la zone bien connue
    // Texte
    var texte = 1.0                 // 1 = annonces en bas à gauche
    var tailleTexte = 17.0          // en pixels pour un écran de 1080 lignes

    static let noms: [String: WritableKeyPath<Reglages, Double>] = [
        "rougeur": \.rougeur, "qualite": \.qualite, "halpha": \.halpha, "etoiles_resolues": \.etoilesResolues,
        "taille_etoiles": \.tailleEtoiles, "opacite_globe": \.opaciteGlobe, "globe_brule": \.globeBrule,
        "trous_noirs": \.trousNoirs, "trous_noirs_style": \.trousNoirsStyle, "trous_noirs_eclat": \.trousNoirsEclat,
        "magnitude_limite": \.magnitudeLimite, "gain_diffus": \.gainDiffus, "sigma_coeur": \.sigmaCoeur,
        "halo1_poids": \.halo1Poids, "halo1_sigma": \.halo1Sigma, "halo2_poids": \.halo2Poids,
        "halo2_sigma": \.halo2Sigma, "halo_lum": \.haloLum, "halo_lum_ref": \.haloLumRef,
        "halo_lum_max": \.haloLumMax, "contraste": \.contraste, "saturation": \.saturation,
        "diametre_max": \.diametreMax, "taille_ref_AL": \.tailleRefAL, "seuil": \.seuil, "champ": \.champ,
        "luminosite": \.luminosite, "images_par_seconde": \.imagesParSeconde, "halos_jeu": \.halosJeu, "definition_max": \.definitionMax,
        "etoiles_max": \.etoilesMax, "taches_max": \.tachesMax,
        "aigrettes": \.aigrettes, "aigrettes_longueur": \.aigrettesLongueur,
        "aigrettes_magnitude": \.aigrettesMagnitude, "aigrettes_angle": \.aigrettesAngle,
        "saturation_halos": \.saturationHalos, "trainee": \.trainee, "poids_etoiles": \.poidsEtoiles,
        "poids_ciel_profond": \.poidsCielProfond, "poids_trous_noirs": \.poidsTrousNoirs, "poids_systemes": \.poidsSystemes,
        "reflets": \.reflets, "reflets_magnitude": \.refletsMagnitude,
        "complement": \.complement, "complement_rayon_AL": \.complementRayonAL,
        "complement_cellule_AL": \.complementCelluleAL, "extinction_kpc": \.extinctionKpc,
        "nebuleuses": \.nebuleuses, "nebuleuses_pas": \.nebuleusesPas, "nebuleuses_gaz": \.nebuleusesGaz,
        "voie_lactee": \.voieLactee, "centre_galactique": \.centreGalactique, "voie_lactee_couleur": \.voieLacteeCouleur,
        "voie_lactee_rayon_AL": \.voieLacteeRayonAL, "voie_lactee_decalage": \.voieLacteeDecalage, "bandeau": \.bandeau, "bandeau_mesures": \.bandeauMesures,
        "obturateur": \.obturateur, "vitesse_depart_AL": \.vitesseDepartAL, "vitesse_max_AL": \.vitesseMaxAL,
        "acceleration": \.acceleration, "duree_contemplation": \.dureeContemplation,
        "duree_virage": \.dureeVirage, "ralenti_etoiles": \.ralentiEtoiles, "lointains": \.lointains, "texte": \.texte, "taille_texte": \.tailleTexte,
        "arc_max": \.arcMax, "inclinaison": \.inclinaison]

    static func lire(_ url: URL?) -> Reglages {
        var r = Reglages()
        guard let url = url, let s = try? String(contentsOf: url, encoding: .utf8) else { return r }
        for ligne in s.components(separatedBy: .newlines) {
            let l = ligne.split(separator: "#", maxSplits: 1, omittingEmptySubsequences: false).first ?? ""
            let kv = l.split(separator: "=", maxSplits: 1).map { $0.trimmingCharacters(in: .whitespaces) }
            if kv.count == 2 && kv[0] == "langue" { r.langue = kv[1]; continue }      // seul réglage en lettres
            if kv.count == 2, let k = noms[kv[0]], let v = Double(kv[1].replacingOccurrences(of: ",", with: ".")) {
                r[keyPath: k] = v
            }
        }
        return r
    }
}

// Où trouver les fichiers : d'abord le dossier du projet (pour l'app de test : on modifie, on appuie sur R),
// sinon les ressources du paquet (.app ou .saver).
struct Ressources {
    let paquet: Bundle
    let dossier: URL?

    func url(_ nom: String) -> URL? {
        if let d = dossier {
            let u = d.appendingPathComponent(nom)
            if FileManager.default.fileExists(atPath: u.path) { return u }
        }
        let n = nom as NSString
        return paquet.url(forResource: n.deletingPathExtension, withExtension: n.pathExtension)
    }
}

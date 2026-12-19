Jeux de données de GaiaVoyage et de Gaia pour Mac OS 9 (format `.dataset`, conteneur GVDS : un fichier, plusieurs entrées). Révision 2, pour les versions r23 et suivantes.

| Fichier | Taille | Contenu | Images/s |
|---|---|---|---|
| `TEST.dataset` | 11 Mo | Mac OS 9 (catalogue « petit ») ; aussi pour GaiaVoyage sur une machine très lente (0,43 million d'étoiles, ciel au quart, pas de halos) | pas de plafond |
| `MINIMAL.dataset` | 16 Mo | déjà dans chaque paquet de l'application : 0,86 million d'étoiles (les plus brillantes, le voisinage du Soleil, une bulle autour de chaque destination), ciel à demi-définition | 60 au plus |
| `MEDIUM.dataset` | 143 Mo | le catalogue complet : 15,2 millions d'étoiles Gaia DR4, nébuleuses, ciel | 30 au plus |

À poser dans le dossier GaiaVoyage, à côté de l'application, avant l'installation (Mac OS 9 : à côté de « Gaia r23 »). Vérification : `SHA256SUMS`.
Chaque jeu porte ses règles (cadence, halos, complément d'étoiles). Le complément recrée, à la volée, les étoiles que le jeu n'a pas : naines rouges surtout dans MEDIUM, étoiles de toutes les couleurs dans MINIMAL et TEST.
Données : ESA/Gaia/DPAC (Gaia DR4, via Gaia Sky), AT-HYG, Roman (NASA), cartes du ciel de Gaia EDR3 ; voir PLAN.txt.

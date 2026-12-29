#!/bin/bash
# Bot M4 — installe sur ce Mac le « runner » de GitHub Actions pour un dépôt d'alollini : le workflow « build »,
# lancé comme d'habitude sur github.com, fait alors compiler ce Mac au lieu d'attendre une machine Apple de GitHub.
#   Installer (une fois par dépôt, sans sudo ; relancer = réparer) :   bash installer.sh NOM-DU-DEPOT
#   Retirer :                                                          bash installer.sh NOM-DU-DEPOT retirer
# Tout est dans ~/bot-m4/NOM-DU-DEPOT. Le service démarre seul à l'ouverture de session (LaunchAgent) ; aucun port
# n'est ouvert : c'est ce Mac qui appelle GitHub. Courriel : adresse et mot de passe d'application Gmail dans le
# trousseau du Mac (« bot-m4-courriel »), jamais dans le dépôt (public).
set -e
DEPOT="${1:?nom du dépôt manquant, ex. : bash installer.sh espacelollini-gaia-voyage-dev}"
COMPTE="alollini"
D="$HOME/bot-m4/$DEPOT"

GH="$(command -v gh || true)"
for g in "$HOME/.homebrew/bin/gh" /opt/homebrew/bin/gh /usr/local/bin/gh; do [ -z "$GH" ] && [ -x "$g" ] && GH="$g"; done
if [ -z "$GH" ] || ! "$GH" auth status > /dev/null 2>&1; then
  echo "L'outil « gh » de GitHub manque ou n'est pas connecté sur ce Mac : le dire dans le fil Bot M4."; exit 1
fi
jeton() { "$GH" api -X POST "repos/$COMPTE/$DEPOT/actions/runners/$1" -q .token; }

if [ "$2" = "retirer" ]; then
  cd "$D" && ./svc.sh stop || true
  ./svc.sh uninstall || true
  ./config.sh remove --token "$(jeton remove-token)"
  echo "Bot M4 retiré pour $DEPOT (le dossier $D peut aller à la corbeille)."; exit 0
fi

mkdir -p "$D" "$HOME/bot-m4/journaux" && cd "$D"
if [ ! -x ./config.sh ]; then
  V="$("$GH" api repos/actions/runner/releases/latest -q .tag_name)"; V="${V#v}"
  echo "1/4  Téléchargement du runner $V (github.com/actions/runner)…"
  curl -fL --progress-bar -o runner.tar.gz \
    "https://github.com/actions/runner/releases/download/v$V/actions-runner-osx-arm64-$V.tar.gz"
  tar xzf runner.tar.gz && rm runner.tar.gz
fi
if [ ! -f .runner ]; then
  echo "2/4  Inscription auprès de $COMPTE/$DEPOT…"
  ./config.sh --unattended --url "https://github.com/$COMPTE/$DEPOT" --token "$(jeton registration-token)" \
    --name bot-m4 --labels bot-m4 --replace
fi
echo "3/4  Service…"
./svc.sh install > /dev/null 2>&1 || true        # déjà installé : sans gravité
./svc.sh start > /dev/null 2>&1 || true

# Dépôt public : le code d'un inconnu (pull request) ne doit jamais tourner ici sans l'accord d'Alex.
"$GH" api -X PUT "repos/$COMPTE/$DEPOT/actions/permissions/fork-pr-contributor-approval" \
  -f approval_policy=all_external_contributors > /dev/null 2>&1 && SUR="oui" || SUR="NON (à régler)"

echo "4/4  Courriel…"
if ! security find-generic-password -s bot-m4-courriel > /dev/null 2>&1; then
  read -r -p "Adresse Gmail qui recevra les messages du bot (Entrée seule = pas de courriel pour l'instant) : " A
  if [ -n "$A" ]; then
    echo "Mot de passe d'application Gmail (16 lettres ; il se crée sur https://myaccount.google.com/apppasswords)."
    read -r -s -p "Le coller ici puis Entrée (rien ne s'affiche) : " P; echo
    P="$(printf %s "$P" | tr -d ' ')"
    [ -n "$P" ] && security add-generic-password -U -s bot-m4-courriel -a "$A" -T /usr/bin/security -w "$P"
  fi
fi
security find-generic-password -s bot-m4-courriel > /dev/null 2>&1 && COURRIEL="réglé" || COURRIEL="pas réglé"

# Les outils de ce Mac savent-ils encore viser Catalina (Intel, macOS 10.15) ? Sinon ce paquet reste chez GitHub.
echo 'print("ok")' > /tmp/bot_m4_essai.swift
xcrun swiftc -runtime-compatibility-version none -target x86_64-apple-macos10.15 /tmp/bot_m4_essai.swift \
  -o /tmp/bot_m4_essai > /dev/null 2>&1 && CATALINA="accepté" || CATALINA="refusé"
rm -f /tmp/bot_m4_essai /tmp/bot_m4_essai.swift

echo
echo "----- À recopier dans le fil Bot M4 -----"
echo "dépôt       : $DEPOT"
echo "macOS       : $(sw_vers -productVersion)"
echo "Xcode       : $(xcodebuild -version 2>&1 | tr '\n' ' ')"
echo "autres Xcode: $(ls -d /Applications/Xcode*.app 2>/dev/null | tr '\n' ' ')"
echo "Catalina    : $CATALINA"
echo "service     : $(./svc.sh status 2>&1 | tail -n 1)"
echo "approbation : $SUR"
echo "courriel    : $COURRIEL"
echo "-----------------------------------------"

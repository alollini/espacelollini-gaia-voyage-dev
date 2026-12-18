#!/bin/bash
# Crée l'étiquette $1 sur le commit en cours, signée en SSH avec le secret SIGNING_KEY (clé privée sans phrase
# secrète ; la clé publique est déclarée comme « clé de signature » dans le compte GitHub d'Alex), et l'envoie.
# Étiquette déjà en ligne : rien n'est changé. La clé n'est jamais affichée et est effacée à la fin.
set -eu
tag="$1"
[ -n "${SIGNING_KEY:-}" ] || { echo "Le secret SIGNING_KEY est absent du dépôt."; exit 1; }
if git ls-remote --exit-code --tags origin "refs/tags/$tag" > /dev/null 2>&1; then
  echo "L'étiquette $tag existe déjà : laissée telle quelle."; exit 0
fi
cle="$RUNNER_TEMP/cle_signature"
trap 'rm -f "$cle" "$cle.pub"' EXIT
umask 077
printf '%s\n' "$SIGNING_KEY" > "$cle"
ssh-keygen -y -f "$cle" > "$cle.pub"          # contrôle que la clé est lisible (ne montre que la partie publique)
git config user.name "Alexandre Lollini"
git config user.email "12020669+alollini@users.noreply.github.com"
git config gpg.format ssh
git config user.signingkey "$cle"
git tag -s -m "GaiaVoyage ${tag#v}" "$tag" "$GITHUB_SHA"
git push origin "refs/tags/$tag"
echo "Étiquette $tag signée et envoyée."

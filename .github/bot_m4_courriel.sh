#!/bin/bash
# Bot M4 — envoie un courriel par Gmail depuis le Mac d'Alex. Adresse et mot de passe d'application : trousseau du Mac
# (« bot-m4-courriel », posés par Outils/bot_m4/installer.sh), rien dans le dépôt. Pas réglé : rien n'est envoyé, sans erreur.
#   bash .github/bot_m4_courriel.sh "sujet" fichier_du_texte
A="$(security find-generic-password -s bot-m4-courriel 2>/dev/null | sed -n 's/.*"acct"<blob>="\(.*\)"/\1/p')"
if [ -z "$A" ]; then echo "courriel pas réglé : rien d'envoyé"; exit 0; fi
M="$(mktemp)"
{ printf 'From: bot M4 <%s>\r\nTo: %s\r\nSubject: =?UTF-8?B?%s?=\r\nMIME-Version: 1.0\r\n' "$A" "$A" "$(printf %s "$1" | base64 | tr -d '\n')"
  printf 'Content-Type: text/plain; charset=utf-8\r\n\r\n'; cat "$2"; } > "$M"
# le mot de passe passe par l'entrée de curl (-K -) : il n'apparaît ni dans la liste des processus ni dans le journal
printf 'user = "%s:%s"\n' "$A" "$(security find-generic-password -s bot-m4-courriel -w)" \
  | curl -sS --ssl-reqd --url smtps://smtp.gmail.com:465 --mail-from "$A" --mail-rcpt "$A" --upload-file "$M" -K - \
  && echo "courriel envoyé : $1" || echo "courriel : envoi impossible (la compilation n'est pas en cause)"
rm -f "$M"

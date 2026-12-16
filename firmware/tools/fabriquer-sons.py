#!/usr/bin/env python3
"""Fabrique src/sons.h a partir des sons du dossier sons/.

    python3 tools/fabriquer-sons.py [dossier d'apercu]

Chaque son est coupe la ou il s'eteint, fondu sur sa fin pour ne pas claquer,
ramene en mono a 22 050 Hz, mis au meme niveau de crete, puis compresse en
ADPCM IMA, quatre bits par echantillon : le quart de la place du PCM, avec un
decodeur de vingt lignes cote boite (src/adpcm.h). L'au revoir a son propre fichier :
les memes notes que l'accueil, do, sol, do, mais en descendant.

Les sons vivent dans le micrologiciel et non sur la carte SD : une boite sans
carte, ou dont la carte est vide, doit quand meme pouvoir dire bonjour.

Si un dossier d'apercu est donne, on y ecrit ce que la boite jouera vraiment,
c'est-a-dire le son repasse par le decodeur, pour l'ecouter avant de graver.
Depend de ffmpeg.
"""
import pathlib, struct, subprocess, sys, wave

HZ = 22050
RACINE = pathlib.Path(__file__).resolve().parent.parent
SOURCES = RACINE / "sons"

# nom dans le code, fichier, fin de la coupe (s), duree du fondu final (s), a l'envers
SONS = [
    ("ACCUEIL",    "box_turn_on.mp3",   1.55, 0.25, False),
    ("ADIEU",      "box_turn_off.mp3",  1.70, 0.35, False),
    ("EFFACE",     "wifi_reset.mp3",    2.80, 1.00, False),
    ("OUBLI",      "box_forgotten.mp3", 1.05, 0.15, False),   # le motif seul : la boite le joue deux fois
    ("CHARGEMENT", "box_loading.mp3",   1.40, 0.50, False),
    ("BATTERIE",   "box_low_bat.mp3",   1.15, 0.15, False),
]

PAS = [7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88,
       97, 107, 118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658,
       724, 796, 876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660,
       4026, 4428, 4871, 5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818,
       18500, 20350, 22385, 24623, 27086, 29794, 32767]
SAUT = [-1, -1, -1, -1, 2, 4, 6, 8]


def decoder_un(quartet, etat):
    """Le meme calcul, au bit pres, que src/adpcm.h."""
    valeur, index = etat
    pas = PAS[index]
    ecart = pas >> 3
    if quartet & 1: ecart += pas >> 2
    if quartet & 2: ecart += pas >> 1
    if quartet & 4: ecart += pas
    valeur = valeur - ecart if quartet & 8 else valeur + ecart
    valeur = max(-32768, min(32767, valeur))
    index = max(0, min(88, index + SAUT[quartet & 7]))
    return valeur, index


def coder(echantillons):
    etat, quartets = (0, 0), []
    for e in echantillons:
        valeur, index = etat
        pas = PAS[index]
        ecart = e - valeur
        q = 8 if ecart < 0 else 0
        ecart = abs(ecart)
        if ecart >= pas: q |= 4; ecart -= pas
        if ecart >= pas >> 1: q |= 2; ecart -= pas >> 1
        if ecart >= pas >> 2: q |= 1
        quartets.append(q)
        etat = decoder_un(q, etat)
    return quartets


def decoder(quartets):
    etat, sortie = (0, 0), []
    for q in quartets:
        etat = decoder_un(q, etat)
        sortie.append(etat[0])
    return sortie


def lire(fichier, fin, fondu, envers):
    filtres = f"atrim=0:{fin},afade=t=in:st=0:d=0.004,afade=t=out:st={fin - fondu}:d={fondu}"
    if envers: filtres += ",areverse"
    brut = subprocess.run(
        ["ffmpeg", "-v", "error", "-i", str(SOURCES / fichier), "-af", filtres,
         "-ac", "1", "-ar", str(HZ), "-f", "s16le", "-"], check=True, capture_output=True).stdout
    e = list(struct.unpack(f"<{len(brut) // 2}h", brut))
    crete = max(1, max(abs(x) for x in e))
    gain = 0.84 * 32767 / crete                  # -1,5 dB sous la pleine echelle, pour tous
    return [max(-32768, min(32767, round(x * gain))) for x in e]


def main():
    apercu = pathlib.Path(sys.argv[1]) if len(sys.argv) > 1 else None
    if apercu: apercu.mkdir(parents=True, exist_ok=True)
    lignes = ["// FICHIER FABRIQUE par tools/fabriquer-sons.py a partir du dossier sons/.",
              "// Ne pas le modifier a la main : changer le son ou la coupe, et relancer l'outil.",
              "#pragma once", "#include <Arduino.h>", "",
              f"constexpr uint32_t SONS_HZ = {HZ};", "",
              "// Deux echantillons par octet, le premier dans les quatre bits de poids faible.",
              "// somme : celle des echantillons decodes, pour verifier le decodeur sous test.",
              "struct Son { const uint8_t* adpcm; uint32_t echantillons; uint32_t somme; };", ""]
    total = 0
    for nom, fichier, fin, fondu, envers in SONS:
        e = lire(fichier, fin, fondu, envers)
        if len(e) % 2: e.append(0)
        q = coder(e)
        rendu = decoder(q)
        bruit = sum((a - b) ** 2 for a, b in zip(e, rendu)) or 1
        rapport = 10 * __import__("math").log10(sum(a * a for a in e) / bruit)
        octets = bytes(q[i] | (q[i + 1] << 4) for i in range(0, len(q), 2))
        somme = sum(x & 0xFFFF for x in rendu) & 0xFFFFFFFF
        total += len(octets)
        print(f"  {nom:<11} {len(e) / HZ:5.2f} s  {len(octets) / 1024:6.1f} Ko  signal sur bruit {rapport:4.1f} dB")
        lignes.append(f"static const uint8_t SON_{nom}_ADPCM[] PROGMEM = {{")
        for i in range(0, len(octets), 24):
            lignes.append("  " + ",".join(str(b) for b in octets[i:i + 24]) + ",")
        lignes.append("};")
        lignes.append(f"static const Son SON_{nom} = {{SON_{nom}_ADPCM, {len(e)}, {somme}u}};")
        lignes.append("")
        if apercu:
            with wave.open(str(apercu / f"{nom.lower()}.wav"), "wb") as w:
                w.setnchannels(1); w.setsampwidth(2); w.setframerate(HZ)
                w.writeframes(struct.pack(f"<{len(rendu)}h", *rendu))
    (RACINE / "src" / "sons.h").write_text("\n".join(lignes))
    print(f"  src/sons.h : {total / 1024:.0f} Ko de sons")


if __name__ == "__main__":
    main()

# Simulateur de transmission numérique : parité et code de Hamming(7,4)

Programme en **langage C** qui simule une chaîne complète de transmission numérique : un message texte ou un fichier JPG est converti en bits, protégé par un code détecteur ou correcteur d'erreurs, envoyé à travers un **canal bruité simulé**, puis contrôlé (et corrigé) à la réception. Des statistiques et un journal des simulations sont produits.

Projet universitaire de groupe (module Réseaux de transmission de données et programmation C, cycle ingénieur en génie informatique, 2026-2027).

## Démo en ligne

👉 **[Ouvrir la démo](https://VOTRE-PSEUDO.github.io/simulateur-transmission/)**

Une **interface web** reprend les algorithmes du programme C (codage, canal bruité, décodage, statistiques). On choisit un texte ou une image JPG, un codage et un taux de bruit, puis on voit le résultat : bits inversés en rouge, octets récupérés, taux de réussite comparé à la théorie, et image reçue.

**Texte, Hamming(7,4), 12 % de bruit :** les caractères faux apparaissent en rouge, et le tableau montre chaque mot émis et reçu avec son syndrome.

![Démo : texte](assets/demo-texte.png)

**Image JPG, Hamming(7,4), 2 % de bruit :** quelques octets restés faux suffisent à abîmer l'image reçue.

![Démo : image](assets/demo-image.png)

> L'interface est un port en JavaScript du programme C, pas le programme C lui-même. Le programme d'origine est dans `src/`. Pour l'essayer en local : télécharger le dépôt et double-cliquer sur `index.html`.

## Fonctionnalités

- Source : texte ASCII (1023 caractères maximum) ou fichier JPG (5 Mio maximum, signature `FF D8 FF` vérifiée). L'image n'est pas décodée en pixels : ses octets sont transmis tels quels.
- Deux codages :
  - **Parité paire (9,8)** : détection des erreurs en nombre impair, sans correction ;
  - **Hamming(7,4)** : chaque octet est coupé en deux groupes de 4 bits, codés chacun sur 7 bits ; corrige **une erreur par mot**.
- **Canal bruité** : chaque bit est inversé indépendamment avec la probabilité choisie (0 à 100 %).
- **Réception** : contrôle de parité, ou calcul du syndrome de Hamming et correction du bit désigné ; affichage paginé et détail d'un octet avec la commande `d N`.
- **Statistiques** : BER du canal, trames altérées et signalées, altérations non signalées, corrections tentées et réussies, octets récupérés, BER après décodage. Rapport enregistré dans `rapport_statistique.txt` et journal daté dans `journal_simulations.txt`.
- Saisies contrôlées (`fgets`, `strtod` avec rejet de NaN et de l'infini), mémoire allouée avec `malloc` et libérée proprement.

## Compilation et utilisation

Un compilateur C11 suffit (gcc, clang ou MSVC), sans bibliothèque externe.

```bash
gcc -std=c11 -Wall -Wextra -pedantic src/simulateur_transmission.c -o simulateur_transmission
./simulateur_transmission          # sous Windows : simulateur_transmission.exe
```

Les étapes se lancent dans l'ordre du menu :

```
1. Charger les données (JPG / Texte)
2. Convertir en binaire
3. Choisir le codage (parité / Hamming)
4. Simuler un canal bruité
5. Vérifier les trames reçues
6. Afficher ET enregistrer les statistiques (.txt)
7. Ajouter la simulation au journal (.txt)
0. Quitter
```

Les fichiers `.txt` sont créés dans le dossier d'où le programme est lancé. Des exemples de résultats se trouvent dans `examples/`.

## Résultats

Un mot de Hamming(7,4) est décodé correctement s'il contient **au plus une erreur**. Avec une probabilité d'inversion `p` par bit, un mot est correct avec la probabilité `P = (1 − p)^7 + 7·p·(1 − p)^6`, et un octet (deux mots) avec `P²`. Les mesures sont proches de la théorie quand l'échantillon est grand :

| Essai | Taux observé | Taux théorique |
|---|---|---|
| JPG, 10 % de bruit (633 octets) | 71,6 % | 72,3 % |
| Texte, 20 % (19 octets) | 31,6 % | 33,3 % |
| Texte, 20 % (5 octets) | 40,0 % | 33,3 % |
| Texte, 12 % (7 octets) | 85,7 % | 63,8 % |

Sur de petits textes, l'écart avec la théorie est normal (peu d'octets, tirages aléatoires). À 20 % de bruit, Hamming(7,4) ne suffit plus : environ deux octets sur trois restent faux.

## Limites

- Hamming(7,4) ne corrige qu'un bit par mot : avec plusieurs erreurs, la « correction » peut ajouter une erreur.
- Un mot qui subit trois erreurs ou plus peut devenir un autre mot valide : rien n'est signalé (compteur « altérations non signalées »).
- La parité ne détecte que les nombres impairs d'inversions et ne corrige rien.
- Les mentions « correction réussie » et « octets récupérés » comparent le résultat à l'original conservé en mémoire : c'est une mesure du simulateur, un vrai récepteur ne peut pas le faire.
- Le JPG est traité comme une suite d'octets, sans reconstitution de l'image dans le programme C (l'interface web, elle, affiche l'image reçue).
- Pistes d'amélioration : Hamming étendu (bit de parité global) pour détecter les doubles erreurs, ou CRC.

## Structure du dépôt

```
index.html    Interface web (démo)
src/          Programme C (simulateur_transmission.c)
assets/       Captures d'écran de l'interface
examples/     Exemples de fichiers produits par le programme
```

## Auteurs et licence

Projet réalisé par **Benhissi Houssem**, **Mhamed Ali Abbar** et **Aziz Jmour**. Code sous [licence MIT](LICENSE).

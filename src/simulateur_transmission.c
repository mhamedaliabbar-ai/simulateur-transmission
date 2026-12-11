/*
 * LIVRABLE 3 - VERSION FINALE - RESEAUX DE TRANSMISSION DE DONNEES ET PROGRAMMATION C
 * Groupe : Benhissi Houssem, Mhamed Ali Abbar, Aziz Jmour
 * Annee universitaire : 2026-2027
 *
 * Objectif : transmettre un texte ASCII ou les octets d'une image JPG
 * a travers un canal bruite simule, puis verifier/corriger les erreurs.
 *
 * Deux codages proposes :
 *   1. Parite paire (9,8) : DETECTION seulement.
 *   2. Hamming (7,4) : CORRECTION d'une erreur par mot de 7 bits.
 *      Un octet est separe en deux groupes de 4 bits => 2 mots de 7 bits.
 *
 * Compilation : gcc -std=c11 -Wall -Wextra -pedantic
 *               simulateur_transmission.c -o simulateur_transmission.exe
 */

#include <errno.h>    /* errno, ERANGE : verification d'une saisie numerique */
#include <math.h>     /* isfinite : refuse NaN et l'infini */
#include <stdint.h>   /* uint16_t : stocker une trame de plus de 8 bits */
#include <stdio.h>    /* printf, fgets, fopen, fread, fprintf */
#include <stdlib.h>   /* malloc, free, rand, srand, strtod */
#include <string.h>   /* strlen, memcpy, strcmp, memset */
#include <time.h>     /* initialiser l'aleatoire et dater les logs */

#define TAILLE_MAX_JPG (5u * 1024u * 1024u) /* 5 Mio */
#define TAILLE_MESSAGE 1024u
#define TAILLE_CHEMIN 1024u
#define OCTETS_PAR_PAGE 32u
#define FICHIER_LOG "journal_simulations.txt"
#define FICHIER_STATISTIQUES "rapport_statistique.txt"

typedef enum {
    AUCUN_CODAGE = 0,
    CODAGE_PARITE = 1,
    CODAGE_HAMMING = 2
} MethodeCodage;

/*
 * Structure Simulation : elle regroupe toutes les donnees d'une transmission.
 * - donnees : octets d'origine (texte ou JPG) ; taille : nombre d'octets.
 * - trames_emises / trames_recues : tableaux de mots codes avant/apres le bruit.
 * - nombre_trames : taille en parite ; 2 * taille en Hamming (7,4).
 * - indicateurs : empechent de transmettre avant d'avoir charge et code.
 */
typedef struct {
    unsigned char *donnees;
    uint16_t *trames_emises;
    uint16_t *trames_recues;
    size_t taille;
    size_t nombre_trames;
    size_t bits_inverses;
    double taux_erreur;
    MethodeCodage methode;
    int conversion_effectuee;
    int codage_effectue;
    int transmission_effectuee;
    char type_source[16];
} Simulation;

/* Resultats calcules apres la transmission (sans modifier la simulation). */
typedef struct {
    size_t bits_transmis;
    size_t bits_inverses;
    size_t trames_alterees;
    size_t trames_signalees;
    size_t corrections_tentees;
    size_t corrections_reussies;
    size_t alterations_non_signalees;
    size_t bits_incorrects_apres;
    size_t octets_corrects;
    size_t octets_incorrects;
    double ber_canal;
    double ber_apres_decodage;
    double taux_reussite;
} Statistiques;

/*
 * libererSimulation : libere les tableaux alloues avec malloc, puis remet
 * la structure a zero. Appelee lorsqu'on charge une nouvelle source et a la fin.
 * Parametre : adresse de la structure Simulation.
 */
void libererSimulation(Simulation *s)
{
    free(s->donnees);
    free(s->trames_emises);
    free(s->trames_recues);
    memset(s, 0, sizeof(*s));
}

/*
 * lireLigne : lecture securisee depuis le clavier avec fgets.
 * Retire le saut de ligne et vide l'excedent si la saisie est trop longue.
 * Retour : 1 = succes ; 0 = fin d'entree ; -1 = saisie trop longue.
 */
int lireLigne(char *texte, size_t capacite)
{
    size_t longueur;
    int caractere, depassement = 0;

    if (fgets(texte, (int)capacite, stdin) == NULL) return 0;
    longueur = strlen(texte);
    if (longueur > 0 && texte[longueur - 1] == '\n') {
        texte[--longueur] = '\0';
    } else {
        caractere = getchar();
        if (caractere != EOF && caractere != '\n') {
            depassement = 1;
            while ((caractere = getchar()) != EOF && caractere != '\n') { }
        }
    }
    if (longueur > 0 && texte[longueur - 1] == '\r') texte[longueur - 1] = '\0';
    if (depassement) { texte[0] = '\0'; return -1; }
    return 1;
}

/*
 * definirSource : installe une source chargee avec succes.
 * L'ancienne source n'est effacee qu'apres validation de la nouvelle.
 * donnees est un tableau dynamique dont Simulation devient proprietaire.
 */
void definirSource(Simulation *s, unsigned char *donnees, size_t taille, const char *type)
{
    libererSimulation(s);
    s->donnees = donnees;
    s->taille = taille;
    snprintf(s->type_source, sizeof(s->type_source), "%s", type);
}

/*
 * saisirMessage : lit un texte ASCII, refuse le vide / les caracteres hors ASCII,
 * puis copie ses octets dans un tableau dynamique. Les caracteres accentues
 * sont exclus car le projet retient l'ASCII simple.
 */
void saisirMessage(Simulation *s)
{
    char texte[TAILLE_MESSAGE];
    unsigned char *copie;
    size_t taille, i;

    printf("\nSaisir le message (ASCII sans accents, max %u caracteres) :\n> ",
           (unsigned)(TAILLE_MESSAGE - 1u));
    if (lireLigne(texte, sizeof(texte)) != 1) { puts("Saisie invalide."); return; }
    taille = strlen(texte);
    if (taille == 0) { puts("Le message ne doit pas etre vide."); return; }
    for (i = 0; i < taille; i++) {
        if ((unsigned char)texte[i] > 127u) {
            puts("Seuls les caracteres ASCII sont acceptes."); return;
        }
    }
    copie = malloc(taille);
    if (copie == NULL) { puts("Memoire insuffisante."); return; }
    memcpy(copie, texte, taille);
    definirSource(s, copie, taille, "TEXTE");
    printf("Message charge : %zu octet(s).\n", s->taille);
}

/* retirerGuillemets : accepte le glisser-deposer d'un chemin entre guillemets. */
void retirerGuillemets(char *chemin)
{
    size_t n = strlen(chemin);
    if (n >= 2 && chemin[0] == '"' && chemin[n - 1] == '"') {
        memmove(chemin, chemin + 1, n - 2);
        chemin[n - 2] = '\0';
    }
}

/*
 * chargerImage : ouvre un JPG en mode binaire (rb), verifie la limite de 5 Mio
 * et lit ses octets avec fread. Il ne decode PAS les pixels de l'image.
 * La signature FF D8 FF est verifiee ; ce n'est pas une validation JPEG complete.
 */
void chargerImage(Simulation *s)
{
    char chemin[TAILLE_CHEMIN];
    FILE *fichier;
    long taille_fichier;
    unsigned char *octets;
    size_t taille;

    printf("\nChemin du JPG (maximum 5 Mio) :\n> ");
    if (lireLigne(chemin, sizeof(chemin)) != 1 || chemin[0] == '\0') {
        puts("Chemin invalide."); return;
    }
    retirerGuillemets(chemin);
    fichier = fopen(chemin, "rb");
    if (fichier == NULL) { perror("Ouverture impossible"); return; }
    if (fseek(fichier, 0, SEEK_END) != 0 ||
        (taille_fichier = ftell(fichier)) < 0 ||
        fseek(fichier, 0, SEEK_SET) != 0) {
        puts("Impossible de determiner la taille du fichier.");
        fclose(fichier); return;
    }
    if (taille_fichier < 3 || (unsigned long)taille_fichier > TAILLE_MAX_JPG) {
        puts("JPG vide, trop petit ou superieur a 5 Mio.");
        fclose(fichier); return;
    }
    taille = (size_t)taille_fichier;
    octets = malloc(taille);
    if (octets == NULL) { puts("Memoire insuffisante."); fclose(fichier); return; }
    if (fread(octets, 1, taille, fichier) != taille) {
        puts("Lecture incomplete."); free(octets); fclose(fichier); return;
    }
    fclose(fichier);
    if (octets[0] != 0xFFu || octets[1] != 0xD8u || octets[2] != 0xFFu) {
        puts("La signature JPEG est incorrecte."); free(octets); return;
    }
    definirSource(s, octets, taille, "JPG");
    printf("JPG charge : %zu octets = %zu bits de donnees.\n", taille, taille * 8u);
}

/*
 * afficherBits : affiche les bits du poids fort vers le poids faible.
 * (1u << bit) construit un masque, et & teste la valeur de ce bit.
 */
void afficherBits(uint16_t valeur, int nombre_bits)
{
    int bit;
    for (bit = nombre_bits - 1; bit >= 0; bit--)
        putchar((valeur & ((uint16_t)1u << bit)) ? '1' : '0');
}

/* compterBits : retourne le nombre de bits egaux a 1 dans un mot. */
int compterBits(uint16_t valeur, int nombre_bits)
{
    int i, total = 0;
    for (i = 0; i < nombre_bits; i++) total += (int)(((unsigned)valeur >> i) & 1u);
    return total;
}

/* pariteEstPaire : 1 si les 9 bits de la trame possedent une parite paire. */
int pariteEstPaire(uint16_t trame)
{
    return compterBits(trame, 9) % 2 == 0;
}

/*
 * encoderHamming : transforme quatre bits utiles (0..15) en sept bits.
 * Positions de controle : 1, 2, 4. Donnees : 3, 5, 6, 7.
 * Chaque bit de controle rend paire la parite de ses positions associees.
 */
uint16_t encoderHamming(unsigned int quatre_bits)
{
    static const int positions_donnees[4] = {3, 5, 6, 7};
    uint16_t mot = 0;
    int i, position, controle;

    for (i = 0; i < 4; i++) {
        if ((quatre_bits >> (3 - i)) & 1u)
            mot |= (uint16_t)(1u << (positions_donnees[i] - 1));
    }
    for (controle = 1; controle <= 4; controle *= 2) {
        int parite = 0;
        for (position = 1; position <= 7; position++) {
            if (position & controle) parite ^= (int)(((unsigned)mot >> (position - 1)) & 1u);
        }
        if (parite) mot |= (uint16_t)(1u << (controle - 1));
    }
    return mot;
}

/*
 * decoderHamming : calcule le syndrome a l'aide des groupes 1, 2, 4.
 * Syndrome 0 : aucune erreur signalee. Syndrome 1..7 : on inverse
 * le bit correspondant, puis on reconstitue les quatre bits de donnees.
 * ATTENTION : plusieurs erreurs peuvent donner une fausse correction.
 * Le parametre syndrome (pointeur) sert a renvoyer le controle effectue.
 */
unsigned int decoderHamming(uint16_t mot_recu, int *syndrome)
{
    static const int positions_donnees[4] = {3, 5, 6, 7};
    int controle, position, s = 0, i;
    unsigned int donnees = 0;

    for (controle = 1; controle <= 4; controle *= 2) {
        int parite = 0;
        for (position = 1; position <= 7; position++) {
            if (position & controle)
                parite ^= (int)(((unsigned)mot_recu >> (position - 1)) & 1u);
        }
        if (parite) s |= controle;
    }
    if (syndrome != NULL) *syndrome = s;
    if (s != 0) mot_recu ^= (uint16_t)(1u << (s - 1));
    for (i = 0; i < 4; i++) {
        donnees = (donnees << 1) |
                 ((unsigned int)(mot_recu >> (positions_donnees[i] - 1)) & 1u);
    }
    return donnees;
}

/*
 * afficherDetailHamming : explication d'un octet pendant la soutenance.
 * Pour chaque demi-octet, montre : mot emis, mot recu, syndrome, position
 * visee par la correction, mot obtenu et 4 bits decodes.
 * La comparaison a l'original est un controle du SIMULATEUR : un vrai
 * recepteur ne connait pas la valeur envoyee.
 */
void afficherDetailHamming(const Simulation *s, size_t indice)
{
    size_t debut = 2u * indice;
    int groupe;
    unsigned int demi_octets[2];
    unsigned char final;

    if (s->methode != CODAGE_HAMMING || !s->transmission_effectuee ||
        indice >= s->taille) return;

    demi_octets[0] = (unsigned int)s->donnees[indice] >> 4;
    demi_octets[1] = (unsigned int)s->donnees[indice] & 0x0Fu;
    printf("\n=======================================================\n");
    printf("  DETAIL HAMMING(7,4) - OCTET %zu\n", indice + 1u);
    printf("=======================================================\n");
    printf("Octet original : ");
    afficherBits(s->donnees[indice], 8);
    printf("  (hexadecimal : %02X)\n", (unsigned)s->donnees[indice]);
    puts("Positions  : 7 6 5 4 3 2 1   (affichage de gauche a droite)");
    puts("Types     : D D D P D P P   (D=donnee, P=parite)");
    puts("Bits de controle aux positions 1, 2 et 4.\n");

    for (groupe = 0; groupe < 2; groupe++) {
        size_t j = debut + (size_t)groupe;
        uint16_t emis = s->trames_emises[j];
        uint16_t recu = s->trames_recues[j];
        int syndrome;
        unsigned int decoded = decoderHamming(recu, &syndrome);
        uint16_t corrige = recu;
        if (syndrome != 0) corrige ^= (uint16_t)(1u << (syndrome - 1));

        printf("--- GROUPE %s (4 bits) ---\n", groupe == 0 ? "HAUT" : "BAS");
        printf("Donnees initiales  : "); afficherBits((uint16_t)demi_octets[groupe], 4); putchar('\n');
        printf("1. Mot emis        : "); afficherBits(emis, 7); putchar('\n');
        printf("2. Mot recu        : "); afficherBits(recu, 7); putchar('\n');
        printf("3. Syndrome C4C2C1: "); afficherBits((uint16_t)syndrome, 3);
        printf(" (decimal %d)\n", syndrome);
        if (syndrome != 0) {
            printf("4. Correction      : inversion du bit en POSITION %d\n", syndrome);
            puts("   (position 1 = bit le plus a droite de la trame)");
        } else {
            puts("4. Correction      : aucune (syndrome nul)");
        }
        printf("5. Mot apres traitement : "); afficherBits(corrige, 7); putchar('\n');
        printf("6. Donnees decodees     : "); afficherBits((uint16_t)decoded, 4); putchar('\n');
        if (corrige == emis && syndrome != 0) {
            puts("Bilan : correction REUSSIE (verification par le simulateur)");
        } else if (corrige == emis) {
            puts("Bilan : mot conforme a l'original");
        } else if (syndrome != 0) {
            puts("Bilan : correction TENTEE, mais mot encore FAUX !");
            puts("        (plusieurs inversions possibles dans ce mot)");
        } else {
            puts("Bilan : mot FAUX NON DETECTE (syndrome nul)");
        }
        putchar('\n');
    }
    final = (unsigned char)((decoderHamming(s->trames_recues[debut], NULL) << 4) |
                            decoderHamming(s->trames_recues[debut + 1u], NULL));
    printf("Octet reconstruit : "); afficherBits(final, 8); putchar('\n');
    printf("Verification      : %s\n",
           final == s->donnees[indice] ? "OCTET RECUPERE" : "ERREUR RESTANTE");
    puts("Note : la reussite est connue grace a l'original conserve dans le simulateur.");
}

/*
 * afficherExempleCorrectionHamming : montre automatiquement un cas de correction.
 * Cherche d'abord une correction reussie, sinon un syndrome non nul ; ainsi
 * l'affichage reste exact meme quand le canal genere plusieurs erreurs.
 */
void afficherExempleCorrectionHamming(const Simulation *s)
{
    size_t i, exemple = s->nombre_trames;
    int syndrome_exemple = 0;
    for (i = 0; i < s->nombre_trames; i++) {
        int sy;
        uint16_t recu = s->trames_recues[i];
        uint16_t apres;
        (void)decoderHamming(recu, &sy);
        if (sy == 0) continue;
        apres = (uint16_t)(recu ^ (uint16_t)(1u << (sy - 1)));
        if (exemple == s->nombre_trames) { exemple = i; syndrome_exemple = sy; }
        if (apres == s->trames_emises[i]) {
            exemple = i;
            syndrome_exemple = sy;
            break;
        }
    }
    puts("\n--- EXEMPLE REEL DE TRAITEMENT HAMMING ---");
    if (exemple == s->nombre_trames) {
        puts("Aucun syndrome non nul : aucune correction declenchee.");
        puts("Un syndrome nul ne prouve pas toujours l'absence d'erreur.");
        return;
    }
    {
        uint16_t emis = s->trames_emises[exemple];
        uint16_t recu = s->trames_recues[exemple];
        uint16_t corrige = (uint16_t)(recu ^ (uint16_t)(1u << (syndrome_exemple - 1)));
        printf("Octet %zu, groupe %s\n", exemple / 2u + 1u,
               (exemple % 2u == 0) ? "HAUT" : "BAS");
        printf("Mot emis    : "); afficherBits(emis, 7); putchar('\n');
        printf("Mot recu    : "); afficherBits(recu, 7); putchar('\n');
        printf("Syndrome    : "); afficherBits((uint16_t)syndrome_exemple, 3);
        printf(" -> position %d\n", syndrome_exemple);
        printf("Mot corrige : "); afficherBits(corrige, 7); putchar('\n');
        puts(corrige == emis ? "Resultat : CORRECTION REUSSIE (simulation)" :
                              "Resultat : CORRECTION TENTEE, MOT ENCORE FAUX");
        printf("Pour tout voir sur cet octet : tapez d %zu dans le tableau.\n",
               exemple / 2u + 1u);
    }
}

/* Renvoie la largeur d'une trame : 9 bits (parite) ou 7 bits (Hamming). */
int largeurTrame(const Simulation *s)
{
    return s->methode == CODAGE_PARITE ? 9 : 7;
}

/*
 * afficherParPages : affiche 32 octets a la fois.
 * En mode Hamming recu, chaque ligne resume un octet ; "d N" affiche
 * les deux trames de cet octet et toutes les etapes de correction.
 */
void afficherParPages(const Simulation *s, int affichage)
{
    size_t page = 0;
    size_t pages = (s->taille - 1u) / OCTETS_PAR_PAGE + 1u;
    char choix[48];

    for (;;) {
        size_t debut = page * OCTETS_PAR_PAGE;
        size_t fin = debut + OCTETS_PAR_PAGE;
        size_t i;
        if (fin > s->taille) fin = s->taille;
        printf("\n--- %s : page %zu/%zu (octets %zu-%zu) ---\n",
               s->type_source, page + 1u, pages, debut + 1u, fin);
        if (affichage == 0) {
            puts("Octet    Hex     Binaire (8 bits)");
        } else if (s->methode == CODAGE_PARITE) {
            puts(affichage == 1 ? "Octet    Original    Trame codee" :
                                  "Octet    Trame emise    Trame recue    Parite");
        } else if (affichage == 1) {
            puts("Octet    Original    Mot HAUT (7 bits)   Mot BAS (7 bits)");
            puts("Chaque octet est coupe en 2 groupes de 4 bits, codes sur 7 bits.");
        } else {
            puts("Octet    Original    Reconstruit    Syndrome H/B    Resultat");
            puts("Un syndrome entre 1 et 7 indique la position du bit a inverser.");
            puts("La comparaison finale est faite avec l'original du simulateur.");
        }

        for (i = debut; i < fin; i++) {
            if (affichage == 0) {
                printf("%-8zu %02X      ", i + 1u, (unsigned)s->donnees[i]);
                afficherBits(s->donnees[i], 8);
            } else if (s->methode == CODAGE_PARITE) {
                printf("%-8zu ", i + 1u);
                if (affichage == 1) {
                    afficherBits(s->donnees[i], 8); printf("    ");
                    afficherBits(s->trames_emises[i], 9);
                } else {
                    afficherBits(s->trames_emises[i], 9); printf("      ");
                    afficherBits(s->trames_recues[i], 9);
                    printf("      %s", pariteEstPaire(s->trames_recues[i]) ? "OK" : "ERREUR");
                }
            } else {
                size_t j = i * 2u;
                printf("%-8zu ", i + 1u);
                afficherBits(s->donnees[i], 8);
                if (affichage == 1) {
                    printf("    "); afficherBits(s->trames_emises[j], 7);
                    printf("             "); afficherBits(s->trames_emises[j + 1u], 7);
                } else {
                    int sh, sb;
                    unsigned int haut = decoderHamming(s->trames_recues[j], &sh);
                    unsigned int bas = decoderHamming(s->trames_recues[j + 1u], &sb);
                    unsigned char final = (unsigned char)((haut << 4) | bas);
                    printf("    "); afficherBits(final, 8);
                    printf("         %d / %d          ", sh, sb);
                    if (final != s->donnees[i]) puts("ERREUR RESTANTE");
                    else if (sh != 0 || sb != 0) puts("OCTET RECUPERE");
                    else puts("DONNEES OK");
                    continue;
                }
            }
            putchar('\n');
        }

        if (affichage == 2 && s->methode == CODAGE_HAMMING) {
            puts("\n[d N] Detail du bit corrige pour l'octet N (exemple : d 1)");
        }
        printf("[Entree] Suivant | [p] Precedent | [q] Menu : ");
        if (lireLigne(choix, sizeof(choix)) != 1) return;
        if (strcmp(choix, "q") == 0 || strcmp(choix, "Q") == 0) return;
        if (strcmp(choix, "p") == 0 || strcmp(choix, "P") == 0) {
            if (page > 0) page--;
            else puts("Vous etes deja sur la premiere page.");
        } else if (choix[0] == '\0' || strcmp(choix, "n") == 0 || strcmp(choix, "N") == 0) {
            if (page + 1u < pages) page++;
            else puts("Derniere page. Tapez q pour revenir.");
        } else if (affichage == 2 && s->methode == CODAGE_HAMMING &&
                   (choix[0] == 'd' || choix[0] == 'D') && choix[1] == ' ') {
            char *fin_lecture;
            unsigned long long numero;
            errno = 0;
            numero = strtoull(choix + 2, &fin_lecture, 10);
            while (*fin_lecture == ' ' || *fin_lecture == '\t') fin_lecture++;
            if (errno != 0 || *fin_lecture != '\0' || numero == 0 || numero > s->taille) {
                printf("Numero invalide : choisissez entre 1 et %zu.\n", s->taille);
            } else {
                char retour[32];
                afficherDetailHamming(s, (size_t)numero - 1u);
                printf("\n[Entree] Retour au tableau : ");
                if (lireLigne(retour, sizeof(retour)) != 1) return;
            }
        } else {
            puts("Choix non reconnu.");
        }
    }
}

/* convertirEnBinaire : affiche les octets sur 8 bits et marque l'etape effectuee. */
void convertirEnBinaire(Simulation *s)
{
    if (s->donnees == NULL) { puts("Chargez d'abord les donnees (option 1)."); return; }
    printf("\nConversion : %zu octet(s) = %zu bits utiles.\n", s->taille, s->taille * 8u);
    s->conversion_effectuee = 1;
    afficherParPages(s, 0);
}

/*
 * calculerParite : pour chaque octet, compte les bits a 1.
 * (compteur % 2) est le bit de controle ; octet << 1 laisse sa place,
 * puis | ajoute ce bit. On obtient des trames de 9 bits.
 */
void calculerParite(Simulation *s)
{
    uint16_t *codes;
    size_t i;
    if (!s->conversion_effectuee) { puts("Convertissez d'abord (option 2)."); return; }
    codes = malloc(s->taille * sizeof(*codes));
    if (codes == NULL) { puts("Memoire insuffisante."); return; }
    for (i = 0; i < s->taille; i++) {
        uint16_t octet = s->donnees[i];
        uint16_t parite = (uint16_t)(compterBits(octet, 8) % 2);
        codes[i] = (uint16_t)((octet << 1) | parite);
    }
    free(s->trames_emises); free(s->trames_recues);
    s->trames_emises = codes; s->trames_recues = NULL;
    s->nombre_trames = s->taille;
    s->methode = CODAGE_PARITE;
    s->codage_effectue = 1; s->transmission_effectuee = 0;
    s->bits_inverses = 0;
    printf("\nParite paire : %zu trames de 9 bits.\n", s->nombre_trames);
    afficherParPages(s, 1);
}

/*
 * coderHamming : separe chaque octet en deux groupes de 4 bits (nibbles).
 * Chacun passe dans encoderHamming : deux trames de 7 bits par octet.
 */
void coderHamming(Simulation *s)
{
    uint16_t *codes;
    size_t i, n;
    if (!s->conversion_effectuee) { puts("Convertissez d'abord (option 2)."); return; }
    n = s->taille * 2u;
    codes = malloc(n * sizeof(*codes));
    if (codes == NULL) { puts("Memoire insuffisante."); return; }
    for (i = 0; i < s->taille; i++) {
        codes[2u * i] = encoderHamming((unsigned)s->donnees[i] >> 4);
        codes[2u * i + 1u] = encoderHamming((unsigned)s->donnees[i] & 0x0Fu);
    }
    free(s->trames_emises); free(s->trames_recues);
    s->trames_emises = codes; s->trames_recues = NULL;
    s->nombre_trames = n;
    s->methode = CODAGE_HAMMING;
    s->codage_effectue = 1; s->transmission_effectuee = 0;
    s->bits_inverses = 0;
    printf("\nHamming(7,4) : %zu trames de 7 bits (2 par octet).\n", n);
    puts("Positions de parite : 1, 2, 4 ; donnees : 3, 5, 6, 7.");
    puts("Apres la transmission, l'option 5 montre le syndrome et les corrections.");
    afficherParPages(s, 1);
}

/* choisirCodage : menu entre la detection par parite et la correction Hamming. */
void choisirCodage(Simulation *s)
{
    char choix[32];
    if (!s->conversion_effectuee) { puts("Convertissez d'abord (option 2)."); return; }
    puts("\n1. Parite paire (detection seulement)");
    puts("2. Hamming(7,4) (correction d'un bit par trame)");
    printf("Votre choix : ");
    if (lireLigne(choix, sizeof(choix)) != 1) return;
    if (strcmp(choix, "1") == 0) calculerParite(s);
    else if (strcmp(choix, "2") == 0) coderHamming(s);
    else puts("Methode inconnue.");
}

/*
 * saisirTauxErreur : accepte un nombre entre 0 et 100 (pourcentage).
 * strtod convertit le texte en double ; les controles refusent saisies invalides,
 * NaN et l'infini. Retour 1 en cas de succes et ecrit dans *taux.
 */
int saisirTauxErreur(double *taux)
{
    char ligne[64], *fin;
    double valeur;
    printf("\nTaux d'erreur par bit (0 a 100 %%) : ");
    if (lireLigne(ligne, sizeof(ligne)) != 1 || ligne[0] == '\0') return 0;
    errno = 0;
    valeur = strtod(ligne, &fin);
    while (*fin == ' ' || *fin == '\t') fin++;
    if (errno == ERANGE || fin == ligne || *fin != '\0' ||
        !isfinite(valeur) || valeur < 0.0 || valeur > 100.0) {
        puts("Taux invalide. Exemple : 10 ou 2.5."); return 0;
    }
    *taux = valeur;
    return 1;
}

/*
 * simulerCanal : chaque bit code est inverse independamment avec une
 * probabilite p = taux/100. XOR (^) avec un masque (1u << j) inverse le bit.
 * Les trames originales restent intactes pour mesurer la transmission.
 */
void simulerCanal(Simulation *s)
{
    uint16_t *recues;
    size_t i, inversions = 0;
    int j, largeur;
    double taux;
    if (!s->codage_effectue) { puts("Choisissez d'abord le codage (option 3)."); return; }
    if (!saisirTauxErreur(&taux)) { puts("Saisie du taux annulee."); return; }
    recues = malloc(s->nombre_trames * sizeof(*recues));
    if (recues == NULL) { puts("Memoire insuffisante."); return; }
    largeur = largeurTrame(s);
    for (i = 0; i < s->nombre_trames; i++) {
        uint16_t trame = s->trames_emises[i];
        for (j = 0; j < largeur; j++) {
            double aleatoire = (double)rand() / ((double)RAND_MAX + 1.0);
            if (aleatoire < taux / 100.0) {
                trame ^= (uint16_t)(1u << j);
                inversions++;
            }
        }
        recues[i] = trame;
    }
    free(s->trames_recues);
    s->trames_recues = recues;
    s->bits_inverses = inversions;
    s->taux_erreur = taux;
    s->transmission_effectuee = 1;
    printf("\nTransmission terminee : %zu trames, %zu bits inverses.\n",
           s->nombre_trames, s->bits_inverses);
}

/*
 * reconstruireOctet : decode un octet a partir des trames recues.
 * En parite : retire le bit de controle (>> 1), sans corriger.
 * En Hamming : corrige (si syndrome != 0) chaque demi-octet puis les reunit.
 */
unsigned char reconstruireOctet(const Simulation *s, size_t indice)
{
    if (s->methode == CODAGE_PARITE)
        return (unsigned char)(s->trames_recues[indice] >> 1);
    else {
        unsigned int haut = decoderHamming(s->trames_recues[2u * indice], NULL);
        unsigned int bas = decoderHamming(s->trames_recues[2u * indice + 1u], NULL);
        return (unsigned char)((haut << 4) | bas);
    }
}

/*
 * calculerStatistiques : mesure la transmission en comparant aux donnees
 * originales (comparaison possible dans une simulation uniquement).
 * BER canal = bits inverses / bits codes transmis.
 * BER apres decodage = bits de donnees encore faux / bits utiles originaux.
 * Reussite = octets identiques apres reception / total d'octets.
 */
int calculerStatistiques(const Simulation *s, Statistiques *stats)
{
    size_t i;
    int largeur;
    if (!s->transmission_effectuee) return 0;
    memset(stats, 0, sizeof(*stats));
    largeur = largeurTrame(s);
    stats->bits_transmis = s->nombre_trames * (size_t)largeur;
    stats->bits_inverses = s->bits_inverses;

    for (i = 0; i < s->nombre_trames; i++) {
        uint16_t envoyee = s->trames_emises[i];
        uint16_t recue = s->trames_recues[i];
        int signalement = 0;
        if (envoyee != recue) stats->trames_alterees++;
        if (s->methode == CODAGE_PARITE) {
            signalement = !pariteEstPaire(recue);
        } else {
            int syndrome;
            uint16_t apres_correction;
            (void)decoderHamming(recue, &syndrome);
            signalement = (syndrome != 0);
            if (signalement) {
                stats->corrections_tentees++;
                apres_correction = (uint16_t)(recue ^ (uint16_t)(1u << (syndrome - 1)));
                if (apres_correction == envoyee) stats->corrections_reussies++;
            }
        }
        if (signalement) stats->trames_signalees++;
        if (envoyee != recue && !signalement) stats->alterations_non_signalees++;
    }
    for (i = 0; i < s->taille; i++) {
        unsigned char recuperee = reconstruireOctet(s, i);
        if (recuperee == s->donnees[i]) stats->octets_corrects++;
        else stats->octets_incorrects++;
        stats->bits_incorrects_apres +=
            (size_t)compterBits((uint16_t)(recuperee ^ s->donnees[i]), 8);
    }
    stats->ber_canal = (double)stats->bits_inverses / (double)stats->bits_transmis;
    stats->ber_apres_decodage =
        (double)stats->bits_incorrects_apres / (double)(s->taille * 8u);
    stats->taux_reussite = 100.0 * (double)stats->octets_corrects / (double)s->taille;
    return 1;
}

/*
 * ecrireStatistiques : ecrit le meme bilan dans le terminal OU dans un fichier.
 * stdout est le terminal ; un FILE ouvert avec fopen est un fichier texte.
 * Le contenu est identique, pour eviter deux resultats differents.
 */
void ecrireStatistiques(FILE *destination, const Simulation *s, const Statistiques *st)
{
    fprintf(destination, "\n========== RAPPORT STATISTIQUE ==========\n");
    fprintf(destination, "Source : %s | Codage : %s\n", s->type_source,
            s->methode == CODAGE_PARITE ? "PARITE (9,8)" : "HAMMING (7,4)");
    fprintf(destination, "Octets utiles : %zu | Trames : %zu\n", s->taille, s->nombre_trames);
    fprintf(destination, "Bits codes transmis : %zu\n", st->bits_transmis);
    fprintf(destination, "Taux de bruit choisi : %.2f %%\n", s->taux_erreur);
    fprintf(destination, "Bits inverses : %zu | BER canal : %.4f %%\n",
            st->bits_inverses, st->ber_canal * 100.0);
    fprintf(destination, "Trames alterees : %zu | Signalees : %zu\n",
            st->trames_alterees, st->trames_signalees);
    fprintf(destination, "Alterations non signalees : %zu\n", st->alterations_non_signalees);
    if (s->methode == CODAGE_HAMMING)
        fprintf(destination, "Corrections tentees : %zu | Reussies (simulation) : %zu\n",
                st->corrections_tentees, st->corrections_reussies);
    fprintf(destination, "Octets recuperes : %zu / %zu (%.2f %%)\n",
            st->octets_corrects, s->taille, st->taux_reussite);
    fprintf(destination, "Bits encore errones apres decodage : %zu | BER : %.4f %%\n",
            st->bits_incorrects_apres, st->ber_apres_decodage * 100.0);
    fprintf(destination, "=========================================\n");
    fprintf(destination, "Note : l'original est connu du simulateur, pas du vrai recepteur.\n");
}

/*
 * afficherStatistiques : affiche le bilan ET l'enregistre dans un fichier .txt.
 * Le mode "a" ajoute les nouvelles simulations sans supprimer les anciennes.
 * L'option 7 permet en plus de constituer un journal compact et date.
 */
void afficherStatistiques(const Simulation *s)
{
    Statistiques st;
    FILE *fichier;
    if (!calculerStatistiques(s, &st)) {
        puts("Aucune statistique disponible : chargez (1), convertissez (2),");
        puts("codez (3), puis simulez la transmission (4).");
        return;
    }
    ecrireStatistiques(stdout, s, &st);
    fflush(stdout);

    fichier = fopen(FICHIER_STATISTIQUES, "a");
    if (fichier == NULL) {
        perror("Impossible d'enregistrer le rapport statistique");
        return;
    }
    ecrireStatistiques(fichier, s, &st);
    if (fclose(fichier) != 0) {
        puts("Erreur lors de la fermeture du rapport statistique.");
        return;
    }
    printf("Rapport sauvegarde dans : %s (dossier de lancement du programme)\n",
           FICHIER_STATISTIQUES);
}

/*
 * verifierParite : affiche les cas reperes par la parite sur les trames recues.
 * La parite ne repare pas les bits et rate les inversions en nombre pair.
 */
void verifierParite(const Simulation *s)
{
    puts("\nVerification de la parite : ERREUR si le nombre de 1 est impair.");
    afficherParPages(s, 2);
}

/*
 * verifierReception : selon le codage, affiche la parite ou le syndrome Hamming.
 * Pour Hamming, un syndrome non nul indique le bit qui sera inverse.
 */
void verifierReception(const Simulation *s)
{
    if (!s->transmission_effectuee) {
        puts("Simulez d'abord la transmission (option 4)."); return;
    }
    if (s->methode == CODAGE_PARITE) verifierParite(s);
    else {
        puts("\n========== RECEPTION : HAMMING (7,4) ==========");
        puts("1. Les mots recus sont controles par syndrome.");
        puts("2. Si syndrome 1..7 : inversion du bit indique.");
        puts("3. On decode les 2 groupes de 4 bits en un octet.");
        puts("4. On compare le resultat a l'original (simulation).");
        puts("Attention : plusieurs erreurs dans un mot peuvent tromper Hamming.");
        afficherExempleCorrectionHamming(s);
        afficherParPages(s, 2);
    }
}

/*
 * sauvegarderLog : ajoute un compte rendu date dans journal_simulations.txt.
 * "a" = ajout sans effacer les anciens comptes rendus.
 * Le fichier est cree dans le dossier courant (par exemple celui de VS Code).
 */
void sauvegarderLog(const Simulation *s)
{
    Statistiques st;
    FILE *fichier;
    char date[40] = "date indisponible";
    time_t maintenant;
    struct tm *locale;
    if (!calculerStatistiques(s, &st)) {
        puts("Aucune transmission a enregistrer."); return;
    }
    fichier = fopen(FICHIER_LOG, "a");
    if (fichier == NULL) { perror("Impossible d'ecrire le log"); return; }
    maintenant = time(NULL);
    locale = localtime(&maintenant);
    if (locale != NULL) strftime(date, sizeof(date), "%d/%m/%Y %H:%M:%S", locale);
    fprintf(fichier, "\n=== Simulation %s ===\n", date);
    fprintf(fichier, "Source=%s; Codage=%s; Octets=%zu; Trames=%zu\n",
            s->type_source, s->methode == CODAGE_PARITE ? "Parite" : "Hamming(7,4)",
            s->taille, s->nombre_trames);
    fprintf(fichier, "Bruit choisi=%.2f%%; Bits transmis=%zu; Bits inverses=%zu\n",
            s->taux_erreur, st.bits_transmis, st.bits_inverses);
    fprintf(fichier, "BER canal=%.4f%%; Trames alterees=%zu; Signalees=%zu\n",
            st.ber_canal * 100.0, st.trames_alterees, st.trames_signalees);
    fprintf(fichier, "Corrections tentees=%zu; Reussies=%zu; Alterations non signalees=%zu\n",
            st.corrections_tentees, st.corrections_reussies, st.alterations_non_signalees);
    fprintf(fichier, "Octets corrects=%zu/%zu; Taux reussite=%.2f%%\n",
            st.octets_corrects, s->taille, st.taux_reussite);
    fprintf(fichier, "Bits faux apres decodage=%zu; BER apres=%.4f%%\n",
            st.bits_incorrects_apres, st.ber_apres_decodage * 100.0);
    if (fclose(fichier) != 0) { puts("Erreur de fermeture du journal."); return; }
    printf("Journal mis a jour : %s (dossier de lancement du programme)\n", FICHIER_LOG);
}

/* afficherMenu : affiche les choix de l'application, sans traiter les donnees. */
void afficherMenu(void)
{
    puts("\n==============================================");
    puts("   SIMULATEUR DE TRANSMISSION - LIVRABLE 3");
    puts("==============================================");
    puts("1. Charger les donnees (JPG / Texte)");
    puts("2. Convertir en binaire");
    puts("3. Choisir le codage (parite / Hamming)");
    puts("4. Simuler un canal bruite");
    puts("5. Verifier les trames recues");
    puts("6. Afficher ET enregistrer les statistiques (.txt)");
    puts("7. Ajouter la simulation au journal (.txt)");
    puts("0. Quitter");
    printf("Votre choix : ");
}

/*
 * main : point d'entree, gere les options du menu et l'ordre des etapes.
 * srand(time(NULL)) initialise la suite pseudo-aleatoire une seule fois.
 * A la sortie on appelle libererSimulation pour eviter les fuites memoire.
 */
int main(void)
{
    Simulation simulation = {0};
    char choix[32], mode[32];
    int lecture;
    srand((unsigned int)time(NULL));
    for (;;) {
        afficherMenu();
        lecture = lireLigne(choix, sizeof(choix));
        if (lecture == 0) break;
        if (lecture == -1) { puts("Choix trop long."); continue; }
        if (strcmp(choix, "0") == 0) break;
        if (strcmp(choix, "1") == 0) {
            puts("\n1. Texte ASCII\n2. Fichier JPG");
            printf("Mode : ");
            if (lireLigne(mode, sizeof(mode)) != 1) puts("Mode invalide.");
            else if (strcmp(mode, "1") == 0) saisirMessage(&simulation);
            else if (strcmp(mode, "2") == 0) chargerImage(&simulation);
            else puts("Mode inconnu.");
        } else if (strcmp(choix, "2") == 0) convertirEnBinaire(&simulation);
        else if (strcmp(choix, "3") == 0) choisirCodage(&simulation);
        else if (strcmp(choix, "4") == 0) simulerCanal(&simulation);
        else if (strcmp(choix, "5") == 0) verifierReception(&simulation);
        else if (strcmp(choix, "6") == 0) afficherStatistiques(&simulation);
        else if (strcmp(choix, "7") == 0) sauvegarderLog(&simulation);
        else puts("Choix invalide (0 a 7).");
    }
    libererSimulation(&simulation);
    puts("Fin du programme.");
    return 0;
}
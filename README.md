# CryptoFlow - Spécifications Techniques (Requirements)

**Projet :** CryptoFlow - Parallel File Encryption/Decryption Pipeline
**Langage :** C 
**Auteure :** Khaoula Aakoubi
**Dépôt Git :** https://github.com/khaoulayaakoubi/cryptoflow

---

## 1. Présentation du projet

CryptoFlow est un pipeline de chiffrement/déchiffrement de fichiers en parallèle développé en C. Le projet implémente un système où un processus coordinateur découpe un fichier en morceaux (chunks), les distribue à N processus travailleurs via des files de messages, chaque travailleur utilisant M threads pour traiter son chunk en parallèle. Les résultats sont collectés et assemblés pour produire le fichier chiffré ou déchiffré final.

Le chiffrement utilisé est un XOR cipher (chiffrement symétrique par ou-exclusif) avec une clé configurable. Le même algorithme est utilisé pour chiffrer et déchiffrer car XOR est son propre inverse : `A XOR K XOR K = A`.

Le projet satisfait les quatre critères exigés par le cours de programmation système :

1. **Multi-processus / Multi-threads** configurable
2. **Recouvrement** (appel système exec)
3. **IPC** : tubes (pipes), mémoire partagée, files de messages
4. **Sémaphores** : Problème des philosophes dinant, Problème du barbier dormant

---

## 2. Critère 1 - Multi-processus / Multi-threads configurable

### 2.1 Multi-processus avec fork()

Le programme crée N processus travailleurs via `fork()`. Le processus parent (coordinateur) est responsable de :

- Lire le fichier d'entrée en entier
- Le découper en chunks de taille configurable (par défaut 64 KB)
- Copier chaque chunk dans un segment de mémoire partagée
- Envoyer un message à la file de messages pour assigner le chunk à un travailleur
- Collecter les résultats via la file de messages
- Assembler le fichier de sortie

Chaque processus travailleur (enfant) :
- Se connecte à la file de messages
- Reçoit les tâches assignées par le coordinateur
- Traite les chunks (chiffrement ou déchiffrement)
- Envoie les résultats au coordinateur
- Rapporte son statut via un pipe

Le nombre de processus est configurable via l'option `-p` en ligne de commande (défaut : 4).

### 2.2 Multi-threads avec pthread

Chaque processus travailleur crée M threads via `pthread_create()` pour traiter son chunk en parallèle. Le chunk est divisé en M sous-parties égales, et chaque thread traite sa sous-partie indépendamment. Cette approche permet de :

- Exploiter les coeurs multiples du processeur
- Réduire le temps de traitement d'un chunk
- Garantir qu'il n'y a pas de conflit d'accès car chaque thread travaille sur une zone mémoire distincte

Les threads sont synchronisés avec `pthread_join()` à la fin du traitement pour s'assurer que toutes les sous-parties sont terminées avant de renvoyer le résultat.

Le nombre de threads par processus est configurable via l'option `-t` en ligne de commande (défaut : 4).

### 2.3 Configurabilité

L'utilisateur peut ajuster la parallélisation en ligne de commande :

```
./cryptoflow -i fichier.txt -p 8 -t 4
```

Cela lance 8 processus x 4 threads = 32 unités de traitement parallèles.

| Paramètre | Option | Défaut | Plage |
|---|---|---|---|
| Nombre de processus | `-p` | 4 | 1-16 |
| Nombre de threads | `-t` | 4 | 1-16 |
| Taille des chunks | `-c` | 65536 (64 KB) | 1024-1048576 |

---

## 3. Critère 2 - Recouvrement (exec)

Le projet utilise l'appel système `execvp()` pour remplacer l'image mémoire d'un processus fils par un programme externe. C'est le mécanisme de recouvrement POSIX.

### 3.1 Implémentation

Le recouvrement est implémenté dans `worker.c` via la fonction `exec_command()`. Le workflow est le suivant :

1. Le processus appelle `fork()` pour créer un fils
2. Le fils appelle `execvp("md5sum", args)` pour calculer l'empreinte MD5 du fichier
3. Le parent lit la sortie du fils via un pipe redirigé (stdout du fils → pipe → parent)
4. Le parent attend la terminaison du fils avec `waitpid()`

### 3.2 Utilisation concrète

Le recouvrement est utilisé pour la vérification d'intégrité :

- **Après chiffrement** : md5sum est exécuté sur le fichier d'entrée pour afficher l'empreinte originale
- **Après déchiffrement** : md5sum est exécuté sur le fichier déchiffré pour comparer avec l'empreinte originale
- Si les empreintes correspondent, le déchiffrement est validé

Cette approche montre que le programme sait déléguer une tâche à un programme externe en utilisant le mécanisme de recouvrement, plutôt que d'implémenter MD5 en interne.

### 3.3 Code clé

```c
int exec_command(const char *command, char *output, size_t out_len) {
    int pipefd[2];
    pipe(pipefd);
    pid_t pid = fork();
    if (pid == 0) {
        close(pipefd[0]);
        dup2(pipefd[1], STDOUT_FILENO);
        close(pipefd[1]);
        execl("/bin/sh", "sh", "-c", command, NULL);
        _exit(127);
    }
    // parent reads from pipe...
    waitpid(pid, NULL, 0);
}
```

---

## 4. Critère 3 - Communication Inter-Processus (IPC)

Le projet utilise les trois mécanismes IPC demandés : les tubes (pipes), la mémoire partagée, et les files de messages.

### 4.1 Tubes (Pipes)

Les pipes sont utilisés pour la communication du statut entre les travailleurs et le coordinateur. Chaque processus travailleur possède un pipe connecté au coordinateur pour lui envoyer des messages de statut.

**Fonctionnement :**
- Un pipe est créé avant le fork pour chaque travailleur
- Le descripteur en écriture est hérité par le fils
- Le travailleur envoie des messages de type `pipe_message_t` contenant :
  - `worker_id` : identifiant du travailleur
  - `status` : 0=inactif, 1=en travail, 2=terminé, -1=erreur
  - `tasks_completed` : nombre de tâches terminées
  - `message` : texte descriptif

**Pourquoi les pipes ?** Les pipes sont simples et unidirectionnels, parfaits pour le reporting de statut où les travailleurs envoient mais ne reçoivent rien par ce canal.

### 4.2 Mémoire partagée (Shared Memory - System V)

La mémoire partagée est utilisée pour stocker les chunks de données à traiter. C'est le canal principal pour le transfert de données volumineuses entre le coordinateur et les travailleurs.

**Fonctionnement :**
- Le coordinateur crée un segment de mémoire partagée avec `shmget()` de taille suffisante
- Il attache le segment avec `shmat()` et y copie les chunks de données
- Les travailleurs attachent le même segment pour lire les chunks à traiter et écrire les résultats
- Après traitement, le coordinateur lit les résultats depuis la mémoire partagée

**Avantage :** La mémoire partagée est le mécanisme IPC le plus rapide car elle évite la copie de données entre l'espace noyau et l'espace utilisateur. Les données sont accessibles directement par tous les processus.

**Clé IPC :** `SHM_KEY_BASE = 0xCF0000`

### 4.3 Files de messages (Message Queues - System V)

Les files de messages sont utilisées pour la distribution des tâches et la collecte des résultats.

**Deux types de messages :**

1. **task_message_t** (coordinateur → travailleurs) : type `MSG_TASK_ASSIGN`
   - `task_id` : identifiant du chunk
   - `chunk_offset` : position dans la mémoire partagée
   - `chunk_size` : taille du chunk
   - `worker_id` : travailleur assigné
   - `operation` : 0=chiffrer, 1=déchiffrer

2. **result_message_t** (travailleurs → coordinateur) : type `MSG_TASK_RESULT`
   - `task_id` : chunk terminé
   - `worker_id` : travailleur qui a terminé
   - `status` : 0=succès, -1=erreur
   - `elapsed_ms` : temps de traitement

**Clé IPC :** `MSG_KEY = 0xCF0001`

**Pourquoi les files de messages ?** Elles permettent une communication asynchrone et structurée avec des types de messages, ce qui facilite le filtrage et la priorisation.

### 4.4 Nettoyage IPC

Toutes les ressources IPC sont nettoyées à la fin de l'exécution via `ipc_cleanup()` : suppression de la file de messages (`msgctl_RMID`), détachement et suppression de la mémoire partagée (`shmctl_RMID`), fermeture des pipes. Le programme gère aussi le nettoyage des ressources résiduelles d'une exécution précédente qui aurait planté.

---

## 5. Critère 4 - Sémaphores

Le projet implémente les deux problèmes classiques de synchronisation demandés : les philosophes dinant et le barbier dormant, en utilisant les sémaphores System V.

### 5.1 Sémaphores System V - Primitives

Les opérations P (wait) et V (signal) sont encapsulées dans des fonctions wrapper :

```c
void sem_wait(int semid, int sem_num) {
    struct sembuf op = { sem_num, -1, 0 };
    semop(semid, &op, 1);
}

void sem_signal(int semid, int sem_num) {
    struct sembuf op = { sem_num, +1, 0 };
    semop(semid, &op, 1);
}
```

Les sémaphores sont créés avec `semget()` et initialisés avec `semctl(SETVAL)`.

### 5.2 Problème des philosophes dinant (Dining Philosophers)

**Contexte dans CryptoFlow :** Les philosophes représentent les processus travailleurs qui doivent accéder à des segments de mémoire partagée (les "fourchettes"). Deux segments adjacents sont nécessaires pour traiter un chunk, tout comme deux fourchettes sont nécessaires pour manger.

**Solution - Algorithme asymétrique :**
Pour éviter l'interblocage (deadlock), une solution asymétrique est utilisée :
- Les philosophes pairs prennent d'abord la fourchette gauche, puis la droite
- Les philosophes impairs prennent d'abord la fourchette droite, puis la gauche

Cette asymétrie brise le cycle d'attente circulaire, condition nécessaire au deadlock. C'est l'une des solutions classiques au problème des philosophes dinant.

**Fonctionnement :**
- Chaque philosophe alterne entre "penser" (simulé par un sleep) et "manger" (accès aux ressources partagées)
- L'acquisition des fourchettes se fait par deux opérations P consécutives sur les sémaphores correspondants
- La libération se fait par deux opérations V
- Le nombre de philosophes est configurable (3-10)

**Lancement :** `./cryptoflow -P` ou `make philosophers`

### 5.3 Problème du barbier dormant (Sleeping Barber)

**Contexte dans CryptoFlow :** Le barbier représente le coordinateur qui traite les tâches, et les clients représentent les requêtes de traitement. La salle d'attente correspond à la file de tâches en attente.

**3 sémaphores utilisés :**

| Sémaphore | Rôle | Valeur initiale |
|---|---|---|
| `mutex` | Protection de la variable `waiting` (accès exclusif) | 1 |
| `customers` | Signale au barbier qu'un client est arrivé | 0 |
| `barber` | Signale au client que le barbier est libre | 0 |

**Fonctionnement du barbier :**
1. Le barbier fait P(customers) - s'il n'y a pas de client, il s'endort (bloque)
2. Quand un client arrive, il fait P(mutex), incrémente `waiting`, V(customers), V(mutex)
3. Le barbier se réveille, fait P(barber) pour indiquer qu'il est prêt
4. Le client fait V(barber) pour réveiller le barbier
5. Le barbier "coupe les cheveux" (traite la tâche)
6. Le client repart

**Gestion de la salle pleine :**
Si un client arrive et que `waiting >= n_chairs`, il ne peut pas entrer. Dans notre implémentation, le client réessaie après un délai au lieu de quitter définitivement, ce qui garantit que tous les clients finissent par être servis. Cela évite les situations où des tâches seraient perdues.

**Lancement :** `./cryptoflow -B 4` (4 chaises) ou `make barber`

---

## 6. Architecture du code source

### 6.1 Structure des fichiers

```
cryptoflow/
├── main.c          -- Point d'entrée, coordinateur, vérification d'intégrité
├── config.c        -- Parsing des arguments, affichage de la configuration
├── config.h        -- Configuration, constantes, structures de données
├── crypto.c        -- Chiffrement XOR, calcul de checksum
├── crypto.h        -- Prototype des fonctions cryptographiques
├── ipc.c           -- Création/gestion/suppression des ressources IPC
├── ipc.h           -- Prototypes IPC
├── sync.c          -- Sémaphores, philosophes dinant, barbier dormant
├── sync.h          -- Prototypes de synchronisation
├── worker.c        -- Logique des travailleurs, threads, recouvrement
├── worker.h        -- Prototypes des travailleurs
├── benchmark.c     -- Comparaison séquentiel vs parallèle
├── benchmark.h     -- Prototypes du benchmark
├── Makefile        -- Compilation, tests, démo
└── .gitignore      -- Fichiers ignorés par Git
```

### 6.2 Dépendances entre modules

```
main.c
├── config.c/h      -- Lecture de la configuration
├── crypto.c/h      -- Chiffrement et checksum
├── ipc.c/h         -- Communication inter-processus
├── sync.c/h        -- Synchronisation (sémaphores)
├── worker.c/h      -- Travailleurs et threads
└── benchmark.c/h   -- Tests de performance
```

### 6.3 Flux d'exécution (chiffrement)

```
1. main() parse les arguments → config_t
2. coordinator_run() :
   a. Lit le fichier d'entrée
   b. Crée les ressources IPC (shm, msgq, pipes)
   c. Découpe le fichier en chunks
   d. Copie chaque chunk en mémoire partagée
   e. Fork N travailleurs
   f. Distribue les tâches via la file de messages
   g. Collecte les résultats via la file de messages
   h. Assemble le fichier de sortie
   i. Vérifie l'intégrité (md5sum via exec)
   j. Nettoie les ressources IPC
```

---

## 7. Compilation et exécution

### 7.1 Compilation

```bash
make
```

Flags utilisés : `-Wall -Wextra -Werror -std=c11 -D_GNU_SOURCE -O2 -lpthread`

- `-Wall -Wextra` : active tous les avertissements
- `-Werror` : traite les avertissements comme des erreurs (zéro warning toléré)
- `-std=c11` : standard C11
- `-D_GNU_SOURCE` : active les extensions GNU (nécessaire pour certaines fonctions POSIX)
- `-O2` : optimisation niveau 2
- `-lpthread` : liaison avec la bibliothèque pthread

### 7.2 Options en ligne de commande

```
./cryptoflow -i <fichier> [OPTIONS]

Options :
  -i <fichier>     Fichier d'entrée (obligatoire)
  -o <fichier>     Fichier de sortie (défaut : auto)
  -k <clé>         Clé de chiffrement (défaut : CryptoFlow2025)
  -p <nombre>      Nombre de processus travailleurs (défaut : 4)
  -t <nombre>      Nombre de threads par travailleur (défaut : 4)
  -c <taille>      Taille des chunks en octets (défaut : 65536)
  -d               Mode déchiffrement
  -v               Mode verbeux
  -b               Lancer le benchmark
  -P               Lancer la démo des philosophes dinant
  -B <chaises>     Lancer la démo du barbier dormant
  -h               Afficher l'aide
```

### 7.3 Exemples d'utilisation

```bash
# Chiffrement avec 4 processus x 4 threads
./cryptoflow -i document.pdf -p 4 -t 4 -v

# Déchiffrement
./cryptoflow -i document.pdf.enc -d -o document.pdf -p 4 -t 4 -v

# Benchmark complet
./cryptoflow -i testfile.bin -b

# Philosophes dinant (5 philosophes)
./cryptoflow -P

# Barbier dormant (4 chaises d'attente)
./cryptoflow -B 4

# Tests rapides via Makefile
make test          # chiffrement
make test_decrypt  # déchiffrement
make verify        # vérification
make benchmark     # benchmark
make philosophers  # philosophes
make barber        # barbier
make demo          # les deux démos
```

---

## 8. Benchmark

Le module benchmark compare les performances du pipeline parallèle avec une exécution séquentielle pure.

**Protocole :**
1. Chiffrement séquentiel du fichier (1 processus, 1 thread) - mesure du temps
2. Chiffrement parallèle avec la configuration choisie - mesure du temps
3. Calcul du speedup = temps_séquentiel / temps_parallèle
4. Déchiffrement et vérification d'intégrité des deux résultats
5. Les résultats sont sauvegardés dans `benchmark_results.csv`

Le benchmark teste plusieurs configurations (1x1, 2x2, 4x2, 4x4, 8x2) et montre l'évolution du speedup en fonction du nombre d'unités de traitement.

---

## 9. Vérification d'intégrité

Le programme vérifie l'intégrité des données après déchiffrement en comparant le fichier déchiffré avec le fichier original :

1. Calcul du checksum du fichier original
2. Calcul du checksum du fichier déchiffré
3. Comparaison des deux checksums
4. Affichage du résultat (MATCH / DIFFER)

Le checksum est calculé par la fonction `compute_checksum()` dans `crypto.c` (somme XOR de tous les octets), et une vérification complémentaire est faite avec `md5sum` via le mécanisme de recouvrement (execvp).

---

## 10. Contraintes et limites

| Paramètre | Valeur maximale |
|---|---|
| Taille de fichier | 64 MB |
| Nombre de chunks | 256 |
| Taille de chunk | Configurable (1 KB - 1 MB) |
| Nombre de processus | 1-16 |
| Nombre de threads par processus | 1-16 |
| Longueur de clé | 255 caractères max |

---

## 11. Environnement de développement

- **Système d'exploitation :** Linux (WSL2 sur Windows)
- **Compilateur :** GCC (gcc)
- **Standard :** C11
- **Bibliothèques :** pthread, System V IPC
- **Gestion de version :** Git
- **Dépôt :** https://github.com/khaoulayaakoubi/cryptoflow

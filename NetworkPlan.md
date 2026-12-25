# Plan réseau pour Solypengine

Ce plan s'appuie sur ce qui existe déjà dans le code. Les points de friction
viennent de `Core::run`, de `PlayerControlSystem` et de l'ordonnanceur.

## Les choix de base

- **Serveur autoritaire, UDP avec asio.** Le serveur est le seul à simuler :
  physique, IA des robots, dégâts. Les clients envoient leurs **inputs** et
  reçoivent des **snapshots**, c'est-à-dire l'état du monde à un tick donné.
- **Un seul exécutable, trois modes** : solo (comme aujourd'hui), serveur sans
  fenêtre, client. Le mode est choisi en ligne de commande. Le solo doit rester
  le cas le plus simple.
- **Le transport est un plugin `.so`, la réplication reste dans le moteur.**
  Seul le transport (sockets, paquets, accusés de réception) passe par un
  plugin, avec le même mécanisme `DLLoader` que le renderer. La réplication
  (savoir quelles entités et quels composants envoyer) va dans le moteur, de
  façon générique : c'est le jeu qui déclare ce qui doit être répliqué.

## Étape 0 : préparer le moteur, sans réseau

C'est l'étape la plus importante. Tout se teste en solo.

1. ✅ **Lancer sans renderer.** *(fait : `./solypengine --headless`, `EngineState::headless`)* Aujourd'hui, `Core` s'arrête si aucun renderer
   n'est trouvé. Le serveur en a besoin : ni catégorie Input ni Graphics, pas
   de raylib, seulement Startup, Game et Shutdown. Le build de tests sans
   raylib prouve que c'est faisable.
2. ✅ **Séparer « lire le clavier » et « bouger le joueur ».** *(fait : `input::PlayerInput` + `input::InputBindings`, rempli par le `PlayerInputSystem` du moteur ; bullethell ne déclare que ses bindings, dans `bullethell/includes/Controls.hpp`)* Aujourd'hui,
   `PlayerControlSystem` lit directement les ressources `ButtonInput` et
   `CursorMovedEvent`, et garde le yaw en interne. Il faut un composant
   `PlayerInput` par joueur (touches sous forme de masque de bits, quelques
   axes analogiques dont le jeu choisit le sens — yaw et pitch pour
   bullethell —, numéro de tick). Un système côté client le remplit depuis le clavier,
   et la simulation ne lit plus que ce composant. En solo, rien ne change. En
   réseau, le serveur remplit ce composant avec les paquets reçus. Au passage,
   ça corrige le yaw qui n'est pas remis à zéro au « Recommencer ».
3. ⬜ **Séparer ce qui simule de ce qui affiche.** *(Solype)* Chaque système de bullethell
   est soit de la simulation (IA, spawn, dégâts, `GameFlow`), soit de la
   présentation (HUD, caméra, overlay, effet de dissolution). Le serveur
   n'enregistre que la simulation. Le jeu reçoit le mode dans `on_init` et
   enregistre ses systèmes en conséquence.
4. ✅ **Simuler à pas fixe.** *(fait : `EngineState::fixed_delta_time`, catégorie `Update`, événements `Tick`/`Frame` — voir le README, « Frame order »)* `Core::run` utilise aujourd'hui un pas variable. Il
   faut un accumulateur qui avance la simulation par ticks fixes, par exemple à
   60 Hz, ce qui fait exactement 2 sous-pas physiques. Le serveur en a besoin
   pour avoir un rythme stable, et la prédiction côté client en aura besoin
   plus tard.
5. ⬜ **Gérer plusieurs joueurs.** *(Solype)* Aujourd'hui, le jeu suppose un seul joueur :
   caméra, IA qui vise « le » joueur, game over. Il faut passer à N entités
   joueur, dont une seule est « locale » côté client.

**Validation :** le solo fonctionne exactement comme avant, et un serveur sans
fenêtre fait tourner bullethell avec un bot qui envoie des inputs aléatoires.

## Étape 1 : le transport (le plugin)

✅ *(fait : `plugins/network`, options `--server` / `--connect` / `--net-*`, tests
`network_tests` — voir le README, « Networking ». Restent pour l'étape 6 : jeton
de poignée de main contre l'usurpation d'adresse, limites de débit.)*

- **Threads.** Asio tourne sur son propre thread, séparé de la thread pool. Il
  dépose les paquets reçus dans une file, et le thread principal la vide au
  début du tick. L'ECS ne voit donc jamais de verrou réseau.
- **En-tête de paquet.** Il contient un identifiant de protocole et de
  version, un numéro de séquence, le dernier numéro reçu (ack) et un champ de
  32 bits qui accuse réception des 32 paquets précédents. Cette méthode est
  classique (Glenn Fiedler) : avec très peu d'octets, on sait ce qui est
  arrivé et on mesure le RTT et les pertes.
- **Deux canaux.**
  - Non fiable : inputs et snapshots. Une perte ne compte pas, le suivant
    remplace.
  - Fiable et ordonné, construit au-dessus des acks : connexion, événements
    de partie (vague, game over), messages rares.
- **Session.** Une poignée de main avec vérification de version,
  l'attribution d'un identifiant client, un heartbeat, un timeout et une
  déconnexion propre.
- **Trois implémentations.**
  - asio en UDP, la vraie.
  - Nulle, pour le solo.
  - **En mémoire**, deux files dans le même processus, pour les tests `ctest`
    sans socket.
- **Simulateur de mauvais réseau** intégré au transport : latence, gigue et
  perte configurables. Sans ça, tout marchera parfaitement en local et cassera
  en vrai.

**Validation :** un ping et le RTT affichés dans l'overlay F3, plus des tests
headless du transport en mémoire sous ASan.

## Étape 2 : réplication minimale

✅ *(fait : `net::Replication`, `net::Replicated` / `Owner` / `LocalAvatar`, inputs
envoyés au serveur ; dans bullethell, joueurs seulement — `NetPlayers.hpp`.
Voir le README, « Replication ».)*

- **Un composant `NetworkId`**, attribué par le serveur, avec une table de
  correspondance vers l'entité locale de chaque côté. Un `ecs::entity` ne peut
  pas servir d'identifiant : il est réutilisé après suppression et diffère
  d'un processus à l'autre.
- **Un registre des composants répliqués.** Le jeu enregistre chaque type avec
  ses fonctions de sérialisation, sous un **identifiant explicite**. Les
  `TypeId` actuels sont des compteurs statiques qui dépendent de l'ordre
  d'appel, donc ils peuvent différer entre serveur et client.
- **Des snapshots complets pour commencer**, sans optimisation. Une entité qui
  apparaît dans un snapshot est créée chez le client, une entité qui en
  disparaît est supprimée. C'est robuste face aux pertes, contrairement à des
  événements « spawn » et « despawn » envoyés à part.
- **Côté client**, les entités répliquées n'ont pas de corps physique
  dynamique : leur `Transform` est écrit par le réseau.
- **Un premier test** : deux clients et un serveur, uniquement les joueurs,
  sans robots.

## Étape 3 : le jeu complet

🟡 *(en partie : le serveur simule tout le jeu en coop — robots, tirs de tous
les joueurs, impacts, caisses, soins et robots demandés au terminal — et
réplique robots (animation et mort comprises), balles, caisses, santé, scores
et nuit ; un joueur mort réapparaît, les autres continuent. Voir
`NetWorld.hpp` et le README. Le client rejoue les ticks avec un léger
retard, adapté à l'arrivée des snapshots (environ 2 ticks en LAN, pas
100 ms fixes), et mélange les transforms entre deux ticks
(`Replication::present`, `--net-interp`). Restent les balles envoyées une
seule fois.)*

- **Interpolation.** Le client affiche le monde avec environ 100 ms de retard,
  en interpolant entre deux snapshots. C'est ce qui rend le mouvement fluide.
- **Robots.** Le serveur envoie l'état d'animation (clip, instant de départ,
  vitesse), jamais les os. Le client anime seul, avec le cache de poses
  existant.
- **Balles.** C'est le point clé pour la bande passante. Ce sont elles qui
  dominent le nombre d'entités. Il ne faut **pas** les répliquer à chaque
  tick : on envoie leur création (origine, direction, vitesse, tick) et le
  client les simule seul, puisqu'elles vont en ligne droite. Le serveur reste
  seul juge des impacts.
- **Caisses et décor.** Ce sont des transforms classiques. Les corps endormis
  ne changent pas, donc ils ne coûteront presque rien une fois le delta en
  place (étape 4).
- **`GameFlow` en multijoueur.** Échap ne peut plus figer le temps du serveur :
  la pause devient un menu local. Le game over arrive quand tous les joueurs
  sont morts.

## Étape 4 : tenir dans le budget

🟡 *(en partie, dans le plugin seulement : chaque client reçoit le delta
contre le dernier tick qu'il a confirmé (message 3), ou tout s'il n'en a
confirmé aucun que le serveur garde encore (64 ticks) ; les transforms
partent en 13 à 19 octets au lieu de 40 (rotation en « smallest three » sur
48 bits, échelle omise quand elle vaut 1). Dans les tests, 500 entités :
13 Ko en entier, 14 octets quand rien ne bouge, 6,7 Ko quand 300 bougent.
Restent les positions quantifiées, les priorités et les mesures dans F3.
Côté bullethell, le temps d'animation des robots change à chaque tick : un
robot qui marche est donc dans chaque delta ; envoyer le début du clip
suffirait.)*

À faire en mesurant, comme pour la physique. Il faut rester sous environ
1 200 octets par paquet pour ne pas dépasser la taille maximale d'un paquet
sur le réseau (MTU).

- **Delta** par rapport au dernier snapshot que le client a confirmé : seuls
  les champs modifiés partent.
- **Quantification** : positions sur 16 bits dans les bornes de l'arène,
  rotations en « smallest three » (on n'envoie que 3 des 4 composantes du
  quaternion).
- **Priorités et pertinence** : ce qui est près du joueur passe en premier, le
  reste sur plusieurs ticks.
- **Mesures** dans l'overlay F3 : octets par tick, taille des snapshots,
  pertes, RTT.

## Étape 5 : prédiction du joueur local

🟡 *(faite dans un autre jeu, `tactical`, qui a son propre dépôt : `net::InputBuffer` répète les 8 dernières commandes
dans chaque paquet et le serveur en consomme une par tick ; le client simule
son joueur avec les mêmes systèmes, garde où il était à chaque tick et ajoute
l'écart que le serveur annonce, au lieu de rejouer la physique
(`NetReceiveSystem`). `Replication::keep_local` empêche un snapshot d'écraser
la position prédite. Reste à l'appliquer à bullethell, et la compensation de
latence des tirs.)*

Sans prédiction, le joueur ressent tout le RTT sur ses propres mouvements.
C'est acceptable en LAN, pénible au-delà de 50 ms.

- Le client applique ses inputs tout de suite, garde l'historique, et quand le
  snapshot du serveur arrive, il **rejoue** les inputs non encore confirmés à
  partir de l'état corrigé.
- **Difficulté :** le joueur est un `RigidBody3D` qui pousse des caisses.
  Rejouer toute la physique côté client coûte cher et ne donne pas un résultat
  identique. Recommandation : un mouvement prédit **cinématique**, limité au
  déplacement, au saut et au sol, et laisser les poussées de caisses au
  serveur.
- Le tir du joueur local est affiché tout de suite côté client, et le serveur
  le confirme ou l'annule.

## Étape 6 : durcissement

- **Le serveur lit des données non fiables.** Chaque lecture de paquet doit
  vérifier les bornes, et les identifiants inconnus sont ignorés. Il faut un
  fuzzing du désérialiseur sous ASan dans les tests.
- **Protocole :** un numéro de version de protocole refusé proprement, et des
  limites de débit par client.
- **Charge :** suivre le temps passé par tick côté serveur quand beaucoup de
  joueurs et de robots sont connectés.

## Dans quel ordre, et pourquoi

L'étape 0 passe en premier parce qu'elle remet en cause l'architecture
actuelle : `Core` qui exige un renderer, le jeu qui lit le clavier dans la
simulation, le pas variable, un seul joueur. Si on la fait avant d'écrire la
moindre ligne réseau, chaque refactor se valide en solo. Ensuite, chaque étape
produit quelque chose de jouable et de mesurable.

## Questions à trancher

*Tranché le 6 décembre 2026 : coop contre les robots, 2 à 4 joueurs, serveur
dédié et hébergement par un joueur, LAN sans prédiction pour la démo.*

1. **Mode de jeu :** coop contre les robots (le plus naturel avec bullethell)
   ou joueurs contre joueurs ? En PvP, il faut compenser la latence pour les
   tirs, ce qui ajoute beaucoup de travail.
2. **Nombre de joueurs visé :** 2 à 4, ou plus ? Ça change le budget de bande
   passante.
3. **Serveur dédié uniquement, ou un joueur peut-il héberger** (client et
   serveur dans le même processus) ? L'hébergement par un joueur est pratique
   pour une démo, et l'architecture ci-dessus le permet si serveur et client
   partagent un même `Core`.
4. **Prédiction (étape 5) indispensable pour ta démo, ou du LAN suffit ?**

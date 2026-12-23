# Vers un FPS tactique : ce qui manque au cœur du moteur

Objectif : un FPS tactique en équipe, original, avec des murs destructibles,
des caméras, des gadgets et un PvP en ligne (2v2 à 5v5).

Ce document liste ce qui doit changer dans le **cœur** de Solypengine, donc
ce qui ne peut pas vivre seulement dans une bibliothèque dynamique.
Le cœur, ici, c'est :

- l'exécutable `engine/` : ECS, boucle `Core`, systèmes natifs
  (`TransformSystem`, `PlayerInputSystem`, `SkeletalAnimationSystem`) ;
- les **contrats** partagés : `IRenderer`, `graphics/components3d.hpp`,
  `components/AudioSource.hpp`, `AssetStore`, `EngineState`.

Les renderers (`graphics/`, `ascii/`) et les plugins (`physics`, `network`)
implémentent ces contrats. Ajouter un champ à un composant partagé ou un
type que le renderer doit dessiner, c'est donc toucher au cœur, même si le
gros du code ira ensuite dans une DLL.

---

## Priorités

| # | Chantier | Gravité sans lui | Taille | État |
|---|---|---|---|---|
| 1 | Entités avec génération | bugs fantômes en réseau et avec les débris | moyenne, mais touche tout | ✅ |
| 2 | Interpolation du rendu entre deux ticks | saccades visibles en vue FPS | petite | ✅ |
| 3 | Squelettes évalués dans le moteur | pas de hitbox par membre côté serveur, pas d'arme en main | grosse | ✅ |
| 4 | Audio 3D dans le contrat | pas de son positionnel (essentiel au genre) | moyenne | ✅ |
| 5 | Nouvelles primitives de rendu | destruction « en escalier », pas d'impacts ni de fumée | moyenne à grosse | ❌ |
| 6 | Données de modèle côté CPU | le serveur headless ignore la géométrie des modèles | moyenne | ✅ |
| 7 | Historique d'état générique | la compensation de latence doit tout réinventer | petite si 1 et 3 sont faits | ✅ dans `tactical/`, joueurs seulement |

État au 23 décembre 2026 ; le jeu commence dans
`tactical/`.

Ordre conseillé : **1 → 2 → 6 → 3 → 4 → 5 → 7**. Le 1 change l'API de
l'ECS, donc il vaut mieux le faire avant d'écrire le jeu. Le 3 dépend du 6.

---

## 1. Entités avec génération

> **Fait** : index + génération (`engine/includes/ecs/Entity.hpp`), et les
> scènes gardent leurs propres ids.

**Aujourd'hui** : `ecs::entity` (`engine/includes/ecs/Entity.hpp`) n'est
qu'un `size_t`. `Registry` remet les ids libérés dans une liste de
recyclage (`delete_entity`, `_is_free`).

**Problème** : une référence gardée vers une entité morte (la cible d'un
gadget, le parent dans `GlobalTransform::_parent`, une entrée de la table
réseau → locale, un drone suivi par une caméra) pointe sans le savoir sur
la **nouvelle** entité qui a récupéré l'id. Un FPS tactique crée et détruit
beaucoup : balles, douilles, débris de mur, grenades, effets. Avec le
réseau en plus, ces bugs seront rares, aléatoires et très pénibles à
trouver.

**À faire** :
- `entity` = index (32 bits) + génération (32 bits). La génération d'un
  index augmente à chaque `delete_entity`.
- `Registry::is_alive(entity)` compare la génération ; les `SparseArray`
  restent indexés par l'index seul, donc pas de perte de perf.
- Les composants qui stockent une entité (`GlobalTransform::_parent`,
  `Hierarchy`, `net::LocalAvatar`…) gardent l'entité complète et vérifient
  `is_alive` avant usage.
- `Command` (création/suppression différées) et `Scene` (JSON) à adapter :
  les scènes doivent sauvegarder des références stables (par nom ou par id
  de scène), pas des index.
- Tests ECS : recycler un id, vérifier qu'une ancienne référence est vue
  morte.

---

## 2. Interpolation du rendu entre deux ticks

> **Fait.** `Core` mélange les placements, `Transform::teleport` évite la
> glissade d'un respawn (transmis aux clients), `ecs::DrawnRotation` fait
> suivre la souris à la vue à chaque image. Le client réseau donne une
> position par tick, le rendu mélange entre ces ticks : pas de cumul.

**Aujourd'hui** : la simulation tourne à pas fixe (`fixed_delta_time`,
1/60 s) et l'affichage jusqu'à 120 fps (`max_fps`).
`EngineState::tick_alpha` est calculé mais **pas utilisé** : le README le
dit, les positions avancent au rythme des ticks.

**Problème** : à 120 fps, une image sur deux montre exactement la même
position. En vue à la première personne, avec une caméra qui suit le
joueur, c'est un tremblement constant. Ça se voit aussi sur tout ce qui
bouge vite (grenades, drones).

**À faire** :
- Garder dans `GlobalTransform` (ou un composant à côté) la transformation
  du **tick précédent**, copiée par `TransformSystem` au début de chaque
  tick.
- Une transformation de rendu = mélange précédent → actuel par
  `tick_alpha` (lerp pour la position, slerp pour la rotation), calculée
  dans la catégorie `Update` ou directement par le renderer.
- Un drapeau « téléporté ce tick » pour ne pas interpoler un respawn ou un
  changement de parent.
- **Exception : la rotation de la caméra du joueur local.** Elle doit
  suivre la souris à chaque image, pas au tick, sinon la visée paraît
  molle. Donc : appliquer le yaw/pitch de l'image courante à la caméra au
  moment du rendu, et seulement la position interpolée.
- Le client réseau mélange déjà les snapshots (`net-interp`) : vérifier que
  les deux mécanismes ne se cumulent pas.

---

## 3. Squelettes évalués dans le moteur

> **Fait** (`engine/includes/animation/Pose.hpp`) : `Pose`, fondu,
> `AnimationLayers`, `BoneRotations`, `AttachToBone`, colliders sur les os.
> `tactical/` s'en sert (hitbox par membre, corps qui plie à l'impact).
> Reste : répliquer couches et rotations.

**Aujourd'hui** : `SkeletalAnimationSystem` n'avance que l'horloge
(`time += dt * speed`). Transformer le temps en pose, c'est le travail du
renderer : il précalcule toutes les poses et les envoie dans une texture lue
par le vertex shader. `SkeletalAnimation` = **un seul clip** à la fois.

**Problèmes** :
- **Pas de hitbox par membre côté serveur.** Le serveur dédié tourne en
  `--headless`, sans renderer, donc il ne sait pas où sont la tête et les
  bras. Pas de headshot qui fait autorité, alors que c'est le cœur d'un FPS
  tactique.
- **Pas de point d'attache** (« socket ») : impossible de mettre une arme
  dans la main, un gadget sur le dos, une lampe sur le canon, en suivant
  l'animation.
- **Pas de mélange** : passer de la marche à la course coupe net, et on ne
  peut pas viser du haut du corps pendant que les jambes courent. Pas non
  plus de pose pilotée par le jeu (se pencher à gauche ou à droite, regarder
  vers le haut ou le bas).

**À faire** :
- Charger le squelette et les clips **dans le moteur** (dépend du point 6),
  et évaluer les poses sur le CPU, dans un système `Game` parallèle.
- Composant `Pose` : matrices des os de l'entité, lisibles par n'importe
  quel système. Le renderer ne fait plus qu'envoyer ces matrices (ou garde
  la texture de poses précalculées comme optimisation pour les PNJ sans
  mélange).
- `SkeletalAnimation` → plusieurs couches : clip + poids + masque d'os
  (haut / bas du corps), fondu entre deux clips sur une durée.
- Rotation d'os imposée par le jeu après l'animation (pitch de visée sur la
  colonne, inclinaison).
- Composant `AttachToBone { entity owner; bone index; offset }` : résolu
  par `TransformSystem` après l'évaluation des poses.
- Les hitboxes elles-mêmes (une boîte ou une capsule par os) peuvent vivre
  dans le jeu ou dans le plugin physique : elles ont juste besoin de `Pose`.
- Coût : 10 joueurs × ~60 os, c'est négligeable sur le CPU. Les robots de
  bullethell peuvent garder le chemin actuel.

---

## 4. Audio 3D dans le contrat

> **Fait** (`components/AudioSource.hpp`, `audio/SoundQueue.hpp`) : volume,
> hauteur, boucle, distance, gauche / droite, `AudioListener`, plusieurs sons
> par tick, coefficient d'occlusion.
> `tactical/` a ses sons, étouffés par les murs. Reste : les événements de
> son en réseau, et de vrais enregistrements.

**Aujourd'hui** : `audio::AudioSource` = un son + `play_requested`. Rien
sur la position, le volume ou la distance.

**Problème** : dans le genre, **entendre où sont les ennemis** (pas,
rechargement, perçage d'un mur, étage au-dessus ou en dessous) fait la
moitié du gameplay.

**À faire dans le contrat** (`components/AudioSource.hpp`) :
- `volume`, `pitch`, `looping` ;
- `spatial` : si vrai, le son est joué à la position de l'entité
  (`GlobalTransform`) ;
- `min_distance`, `max_distance`, courbe d'atténuation ;
- un composant `AudioListener` (en général sur la caméra du joueur) ;
- plusieurs sons par entité (une file de requêtes plutôt qu'un booléen),
  sinon deux tirs dans le même tick n'en jouent qu'un ;
- plus tard : **occlusion** (atténuer ou filtrer un son derrière un mur),
  calculée par le jeu ou le moteur avec un raycast, transmise au backend en
  un coefficient.

**Dans les renderers** : raylib n'a pas de spatialisation intégrée ;
calculer le volume et le panoramique gauche/droite à partir de la position
relative de l'écouteur suffit pour commencer. L'ASCII peut ignorer les
nouveaux champs.

**Réseau** : le serveur ne joue pas de son, il envoie des événements
(« tir à telle position ») que chaque client joue lui-même.

---

## 5. Nouvelles primitives de rendu

Chacune demande un composant dans `components3d.hpp` (le contrat), puis son
implémentation dans `graphics/` (et, si on veut, dans `ascii/`).

### 5a. Meshes générés à l'exécution
Pour des murs qu'on troue **proprement** (pas seulement en blocs). Le jeu
fournit les sommets, normales, UV et indices ; le renderer les envoie au
GPU et les met à jour quand ils changent.
- `AssetStore` : un `MeshAsset` construit à partir de données en mémoire,
  pas d'un chemin de fichier, avec une version pour les mises à jour.
- Alternative sans ce chantier : un mur = grille de petits `Cuboid`, déjà
  dessinés instanciés. Ça marche dès aujourd'hui, mais les trous sont « en
  escalier ». Bon choix pour un premier prototype.

### 5b. Décals
Impacts de balles, brûlures, traces sur les murs : une texture projetée sur
une surface. Composant `Decal { texture; taille; durée de vie }`, avec une
limite globale (les plus vieux disparaissent).

### 5c. Particules
Fumée (qui doit **bloquer la vue**, donc aussi un volume pour les raycasts de
visibilité côté jeu), poussière de destruction, étincelles, éclats. Un
`ParticleEmitter` dans le contrat, simulé par le renderer (purement
visuel, pas répliqué).

### 5d. Transparence
Vitres, fumée, effets. Aujourd'hui tout est opaque. Il faut une passe
triée de l'arrière vers l'avant après les objets opaques.

### 5e. Effets d'écran (post-process)
Aveuglement d'une grenade flash, vision brouillée, dégâts, vignette. Une
ressource `ScreenEffects` (intensités) lue par le renderer, appliquée en
fin de rendu.

### 5f. À vérifier
- **Limite de 8 lumières** par vue : un intérieur avec beaucoup de lampes
  et de lampes torches peut la dépasser. La règle actuelle (les plus
  proches de ce qu'on regarde) suffit sans doute au début.
- **Vue de l'arme** (« viewmodel ») : dessiner l'arme du joueur avec son
  propre champ de vision et sans qu'elle traverse les murs. Soit une seconde
  caméra dessinée par-dessus (les render targets existent déjà), soit un
  réglage de profondeur.

---

## 6. Données de modèle côté CPU

> **Fait** (`engine/includes/animation/Model.hpp`) : squelette, clips et
> triangles lus par le moteur, sans bibliothèque en plus ; le renderer ASCII
> s'en sert. raylib relit encore le fichier (textures, envoi au GPU).
> Reste : les collisions contre des triangles, dans le plugin physique.

**Aujourd'hui** : les assets de l'`AssetStore` ne sont que des chemins.
C'est le renderer qui ouvre les `.glb`. En `--headless`, personne ne les
lit.

**Problème** : le serveur a besoin du **squelette et des clips** (point 3)
et, pour le décor, de la **géométrie** (collisions contre les murs et le
sol de la carte, si on ne veut pas tout recouvrir de boîtes à la main).

**À faire** :
- Un chargeur glTF dans le moteur (cgltf, ou celui qu'utilise déjà raylib)
  qui donne, sans GPU : squelette, clips, et éventuellement les triangles.
- Le renderer réutilise ces données au lieu de recharger le fichier.
- Le plugin physique pourra ensuite offrir des collisions contre des
  triangles (un `Shape::Mesh` statique).

---

## 7. Historique d'état générique

> **Fait pour les joueurs**, dans `tactical/` et non dans le cœur :
> `Soldier::past` garde un quart de seconde, le client envoie le tick qu'il
> voyait (`Replication::presented_tick`), `as_seen` replace la cible. Les
> hitbox d'un joueur se calculent depuis sa posture, donc pas besoin d'un
> historique générique. Reste : les robots, si on les remet en ligne.

Pour la **compensation de latence** : quand un client tire, le serveur doit
vérifier le tir dans le monde tel que *ce client* le voyait, soit 50 à
150 ms plus tôt.

**Ce qui relève du cœur** : un moyen de garder, pour une liste de
composants, les N derniers ticks et de les remettre temporairement en
place (ou de les lire « au tick T »). `ComponentInfo` (ajouté pour
l'éditeur) donne déjà une description générique des composants : il peut
servir de base.

**Ce qui relève du plugin réseau** : choisir quoi garder (positions +
`Pose`), retrouver le tick vu par le client, faire le raycast dans le
passé, tout remettre en place.

---

## Ce qui n'a PAS besoin du cœur

Pour mémoire, à faire dans des plugins ou dans le jeu :

| Où | Quoi |
|---|---|
| `plugins/physics` | ✅ capsules pour les joueurs ; CCD pour les projectiles rapides, collisions contre des meshes (après le point 6) ; ✅ filtres de raycast par canal (balles, vue, son) |
| `plugins/network` | étape 5 de `NetworkPlan.md` (prédiction du joueur local, réconciliation), compensation de latence (après 3 et 7), réplication des murs détruits (état compact : un bit par bloc) |
| plugin `destruction` (nouveau) | découper un mur en blocs ou en morceaux, propager les dégâts, créer les débris physiques, signaler à la grille d'occlusion (`SceneOccluders`) que le mur a changé |
| le jeu | rounds, phases préparation / action, attaque / défense, objectif, gadgets, caméras (render targets + UI diégétique déjà dispo), drones, HUD |

---

## Proposition de jalons

1. ✅ **Fondations** : points 1 et 2. Le jeu actuel (bullethell) doit tourner
   pareil, en plus fluide.
2. **Un joueur, une carte** (prototype dans `tactical/`, bâtiment fait à
   partir d'une graine) : vue FPS, arme en main (points 3 et 6), murs
   en blocs de `Cuboid` (sans le point 5a), sons positionnels (point 4).
3. ✅ **Deux joueurs en ligne** : prédiction locale, hitboxes par os,
   compensation de latence (point 7), murs détruits répliqués.
4. **Le jeu** : rounds, objectif, caméras, gadgets, décals, particules,
   fumée, flash (point 5).
5. **Finition** : meshes générés pour des trous propres (5a),
   transparence, occlusion du son.

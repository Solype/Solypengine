# Contribution de la petite épine de pin

Ce qui, dans Solypengine, vient de toi. Bilan établi le 2026-10-06 à partir de
l'historique git : 162 commits depuis le 22 juin 2026. Un commit compte comme
« fait avec Claude » s'il porte la ligne `Co-Authored-By: Claude`.

## Ce que tu as construit seul (22 juin → 11 septembre, 48 commits)

- **L'architecture du moteur.** Tu as d'abord fait un modèle acteurs/composants,
  puis tu as basculé vers un **ECS** le 19 juillet. C'est la décision qui
  structure tout le reste.
- **Le cœur de l'ECS :**
  - `sparse_array` ;
  - le `registry` ;
  - `Query` (ton ancien « zipper ») ;
  - les **ressources** ;
  - la hiérarchie `Transform` / `GlobalTransform` ;
  - `Command`, pour créer et détruire des entités sans risque entre threads ;
  - le `SystemManager`, avec les **dépendances entre systèmes déduites des
    composants** qu'ils utilisent ;
  - le `SystemRunner` ;
  - la **thread pool**, et la concurrence dans le registry.
- **L'ouverture vers l'extérieur :** l'interface `IRenderer` et le backend
  raylib, `AssetStore`, `Color`, le `DLLoader` et le lister de dossiers (repris
  de tes projets Epitech).

## Ce qu'il en reste aujourd'hui

Mesuré avec `git blame` le 2026-10-06 :

| Partie | Lignes encore issues de tes commits |
|---|---|
| Cœur ECS (`engine/*/ecs`) | **1753 / 2856 (61 %)** |
| Chargement des plugins (`engine/*/environment`) | **320 / 334 (96 %)** |
| Renderer raylib (`graphics/src`) | 140 / 2219 |
| Physique 3D | 0 / 1821 |
| bullethell | 0 / 1290 |

Les fondations sont les tiennes, et elles ont tenu. Les optimisations du
6 octobre (accès aux composants par numéro de type, validité des entités) ont
accéléré ton registry sans toucher à sa conception.

## Ce qui a été fait avec Claude (depuis le 17 septembre)

- 76 commits portent la mention de co-auteur : le rendu 3D (lumières, ombres,
  shaders, modèles animés), le jeu bullethell, la physique 2D puis 3D, et les
  passes d'optimisation.
- 38 commits de la même période n'ont pas de mention de co-auteur.
  L'historique ne permet pas de savoir s'ils sont de toi seul ou issus de
  sessions sans attribution.
- La physique 3D a été entièrement écrite pendant ces sessions. C'est normal
  de ne pas la connaître de l'intérieur. La section « Physics 3D » du README
  en donne un résumé.

## Ce qui n'apparaît pas dans les lignes

C'est toi qui décides de ce que devient le moteur :

- un ECS plutôt que des acteurs, et le jeu et le renderer chargés en
  plugins `.so` ;
- passer le jeu en 3D ;
- une physique **maison** plutôt qu'une bibliothèque ;
- un serveur autoritaire en UDP pour le réseau ;
- garder la thread pool, même quand son coût dépasse son gain du moment.

C'est toi aussi qui as imposé la méthode : mesurer avant d'optimiser, et
profiler en Debug avant de confirmer en Release. Le diagnostic qui a lancé les
optimisations physiques du 6 octobre, « le monde physique est recréé à chaque
frame », était le tien.

## Pour la suite

Le meilleur moyen de t'approprier la physique, c'est d'en modifier un morceau
toi-même. Une **capsule** pour les personnages, par exemple : elle est dans le
TODO, et elle touche la narrowphase sans tout casser.

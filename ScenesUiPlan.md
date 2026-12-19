# Plan : plusieurs scènes, et des UI plus simples

Répartition : **[Toi]** = le moteur (`engine/`), **[Claude]** = tout ce qui
est en `.so` (plugins, `graphics/`, `ascii/`, éditeur, bullethell).

Principe : le moteur ne reçoit que ce que deux `.so` doivent partager, ou ce
qui doit se faire entre deux images. Le reste va dans deux nouveaux plugins,
`scenes` et `ui`.

**État au 19/12/2026 : les quatre étapes sont faites**, toutes par Claude, à ta
demande.

## Ce qui bloque aujourd'hui

Scènes :

- `SceneObject` ne retient que l'id de l'objet. Deux scènes ont chacune un
  objet 3 : l'éditeur et la sauvegarde les confondraient.
- Les ids d'entités sont réutilisés aussitôt (`registry::create_entity`),
  sans numéro de génération. Changer de scène au milieu d'une phase est donc
  dangereux : une commande en attente viserait une nouvelle entité.
- `delete_entity` ne supprime pas les enfants : leur `_parent` désignerait
  ensuite une autre entité.
- Une seule `ecs::Scene` (ressource), et un seul brouillon (`SceneDraft`)
  quand l'éditeur recharge le jeu.
- `Scene::load` ne lit que le disque, pas les fichiers intégrés au paquet.

UI :

- Les positions sont calculées à la main, en pixels, une fois au démarrage.
- Chaque texte est une entité à garder (`HudEntities` : 10 champs), à montrer
  et à cacher soi-même.
- La zone cliquable d'un menu est recalculée à part du dessin
  (`MenuPointerSystem` et `HudSystem`).
- Seul le rendu connaît la taille d'un texte, donc rien ne peut s'y adapter.
- Les textes passent toujours par-dessus les rectangles : impossible de
  poser une fenêtre sur un texte.

## Étape 1 : scènes, côté moteur (faite)

1. **`SceneObject` dit de quelle scène il vient** (`scene/Scene.hpp`).

   ```cpp
   struct SceneObject { std::uint32_t scene; std::uint32_t id; };
   ```

   Chaque `Scene` prend un numéro unique à sa construction
   (`std::uint32_t Scene::number() const`). À adapter dans `Scene.cpp` :
   `instantiate`, `add`, `object_of`, `start_transform`, et `value_to_json`
   pour les champs qui désignent une entité (une entité d'une autre scène
   s'écrit `null`).

2. **Un point sûr entre deux images** (`ecs/EngineState.hpp`, `Core.cpp`).

   ```cpp
   // Run once each by Core at the end of the frame, no system running.
   std::vector<std::function<void(ecs::registry&)>> between_frames;
   ```

   À vider dans `Core::run`, juste avant `process_library_requests()` : un
   plugin déchargé ensuite ne laisse pas de fonction derrière lui. Faire un
   `swap` avant de les appeler, car l'une peut en ajouter une autre.

3. **Un brouillon par scène** : `SceneDraft` devient une map, chemin vers
   texte et `modified`. `keep()` ajoute le sien, `resume()` prend le sien.

4. **`Scene::load` lit d'abord les fichiers intégrés**
   (`assets::find_embedded_file`), puis le disque.

Tests, dans `bullethell/tests/scene_tests.cpp` : deux scènes avec les mêmes
ids, chacune enregistrée sans toucher à l'autre ; deux brouillons.

## Étape 2 : scènes, côté plugins (faite)

1. **Plugin `scenes`** (`plugins/scenes`).

   ```cpp
   auto scenes = sys.resource<scenes::Scenes>();
   scenes->open("arena");        // remplace tout
   scenes->add("pause_menu");    // par-dessus
   scenes->remove("pause_menu");
   ```

   - Un nom par fichier de `scenes/`. Le changement se fait à la fin de
     l'image, par `between_frames`.
   - `scenes::Persistent` : ce composant garde une entité, et ses enfants,
     quand on change de scène (le joueur, par exemple). Tout le reste part, y
     compris ce que les systèmes ont créé (balles, robots).
   - `scenes::Settings::opened`, une fonction du jeu appelée une fois la scène
     ouverte, pour remettre un état à zéro. Elle remplace l'événement `Opened`
     prévu : avec lui, une image passait avant la remise à zéro.
   - Vérifier que la physique n'attribue pas l'état d'un ancien corps à une
     nouvelle entité du même numéro.
2. **Éditeur** : liste des scènes ouvertes, en ouvrir une, en créer une,
   choisir celle où vont les nouveaux objets. Enregistrer écrit toutes celles
   qui ont changé. Play part de la scène affichée.
3. **bullethell** : `on_init` ne garde que le joueur. Le menu et l'arène
   deviennent deux scènes, plus un second niveau pour l'essai. Tous les
   fichiers de `scenes/` sont livrés et mis dans le paquet, ce qui remplace
   `EmbeddedScenes.hpp`.

## Étape 3 : UI, côté moteur (faite)

1. **L'ordre de dessin** (`components/components2d.hpp`).

   ```cpp
   // Drawn over lower ones, whatever the kinds. Without it: 0.
   struct Layer { int order = 0; };
   ```

   À enregistrer dans `Core::register_native_components` et à décrire dans
   `NativeDescriptions.cpp`.

2. **La taille d'un texte** (nouveau `graphics/TextMetrics.hpp`).

   ```cpp
   // Resource. Set by the renderer, in pixels. Without one (headless), an
   // estimate.
   struct TextMetrics {
       std::function<glm::vec2(components2d::Text const&)> measure;
   };
   ```

   À créer dans `register_native_resources`, avec l'estimation par défaut.

## Étape 4 : UI, côté plugins (faite)

1. **`graphics` et `ascii`** : dessiner selon `Layer`, remplir `TextMetrics`,
   fenêtre redimensionnable qui met `WindowInfo` à jour.
2. **Plugin `ui`** (`plugins/ui`) : des composants, donc modifiables dans
   l'éditeur et enregistrés dans une scène.

   | Composant | Rôle |
   |---|---|
   | `ui::Box` | ancrage à l'écran ou au parent, marge, taille fixe, en % ou selon le contenu |
   | `ui::Stack` | range ses enfants en ligne ou en colonne, avec un espacement |
   | `ui::Button` | une action (`"play"`), couleurs au survol et sélectionné |
   | `ui::Label` | un texte avec des valeurs : `"Kills : {kills}"` |
   | `ui::Bar` | une jauge reliée à une valeur : `"health"` |
   | `ui::Field` | une saisie de texte |

   Côté jeu, il ne reste que ça :

   ```cpp
   values->set("kills", stats->kills);
   for (auto const& click : clicks->take())
       if (click.action == "play") scenes->open("arena");
   ```

   La souris, le clavier et la sélection sont gérés une fois, à partir des
   rectangles réellement dessinés.
   `Clicks` est une file et non un événement : une image peut passer sans
   aucun tick, et le jeu raterait le clic.
3. **bullethell** : un écran = une scène, au nom en `ui_` pour ne pas être
   pris pour un niveau (`ui_menu`, `ui_pause`, `ui_game_over`, `ui_join`,
   `ui_hud`...). `Hud.cpp` et `MenuPointerSystem` ont disparu,
   `GameFlowSystem` ne garde que les règles. `HudSystem` reste, pour donner
   leurs valeurs aux écrans.
4. **Éditeur** : voir et déplacer les éléments d'UI dans la vue.

## Ordre

```
1 [Toi] ──> 2 [Claude] ──┐
                         ├──> 4.3, 4.4 [Claude]
3 [Toi] ──> 4.1, 4.2 ────┘
```

Les étapes 1 et 3 sont indépendantes : commence par celle que tu veux.

## Hors de la première version

- **Le réseau.** Un client reçoit déjà le monde du serveur. Il faudra en plus
  que le serveur annonce sa scène. D'ici là, en ligne, seule l'arène.
- **Charger une grosse scène en arrière-plan** : elle l'est d'un coup, entre
  deux images.
- **Des systèmes propres à une scène** : un système sans entités à traiter ne
  fait rien, ça suffit pour commencer.

## À décider

1. Ce qui survit à un changement de scène : fait avec seulement ce qui porte
   `Persistent`.
2. Les écrans : en fichiers de scène.

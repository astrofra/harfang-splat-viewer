# Intégration du SDK C++ HARFANG

Retour à la [feuille de route](ROADMAP.md). Cette note documente le jalon M0 et les vérifications effectuées le 19 décembre 2026.

**Résultat** — Sur macOS ARM64, un projet CMake indépendant a compilé et lié en C++14 les appels Forward, Gaussian Splat et Dear ImGui contre HARFANG 3.4.0 installé. Son exécutable a relu des HGS2 issus de vraies réductions. Le test exécute la lecture CPU. Le rendu dans une fenêtre et la distribution Windows restent à valider.

## Frontière entre les deux projets

| Produit livré par la construction HARFANG | Utilisation par le viewer |
| --- | --- |
| `cppsdk/` | Paquet CMake, en-têtes publics, bibliothèques et dépendances dynamiques. C’est la seule interface de liaison avec HARFANG. |
| `assetc/` | Outils exécutables de la même révision. `assetc` et `shaderc` préparent les ressources. `gsplatc` et `gauss_simplify` traitent les documents. |
| Lot de shaders `core/` | Sous-ensemble versionné du paquet de ressources HARFANG, livré séparément du SDK. Le producteur le prépare une fois. Le viewer peut ensuite le compiler sans dépôt moteur. |

Le CMake du viewer ne doit jamais appeler `add_subdirectory` sur HARFANG, télécharger ses sources, inclure ses répertoires privés ou chercher des bibliothèques dans un ancien `build/`. Un SDK incomplet doit provoquer une erreur de configuration explicite. Le test d’indépendance consiste à reconstruire le viewer en ne lui fournissant que ces trois produits et son propre dépôt.

Dans la révision examinée, `harfang3d-studio/CMakeLists.txt` utilise `add_subdirectory("${HG_SRC_DIR}" harfang)`. Retenir de Studio le comportement de l’inspecteur et les proportions de `studio/core/ui_theme.cpp`. Son mécanisme de construction introduirait ici une dépendance aux sources du moteur.

## 1. Produire le SDK avant de configurer le viewer

Exemple pour macOS Apple Silicon avec Ninja, depuis le répertoire contenant `harfang3d/`, `FABGen/` et `harfang-splat-viewer/`. Les sous-modules du moteur et un environnement Python fonctionnel pour FABGen sont nécessaires à cette étape. Les dossiers de compilation peuvent être recréés à vide.

```sh
cmake -S harfang3d -B build/hg-sdk -G Ninja \
  -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX="$PWD/install" \
  -DHG_FABGEN_PATH="$PWD/FABGen" \
  -DPython3_EXECUTABLE="$PWD/.venv-fabgen/bin/python3" \
  -DHG_BUILD_CPP_SDK=ON -DHG_BUILD_ASSETC=OFF -DHG_GRAPHIC_API=MTL \
  -DHG_BUILD_ASSIMP_CONVERTER=OFF -DHG_BUILD_FBX_CONVERTER=OFF \
  -DHG_BUILD_GLTF_IMPORTER=OFF -DHG_BUILD_GLTF_EXPORTER=OFF \
  -DHG_BUILD_LEGACY_ARCHIVE=OFF -DHG_ENABLE_XMP_AUDIO=OFF \
  -DHG_SCENE_PHYSICS_BACKEND=none -DHG_ENABLE_RECAST_DETOUR_API=OFF
cmake --build build/hg-sdk --config Release --target engine --parallel 6
cmake --install build/hg-sdk --config Release
```

**Point vérifié sur cette révision** — `HG_BUILD_CPP_SDK=ON` active la production du SDK. Avec Ninja, `engine` est la cible qui construit le moteur et ses dépendances. `cppsdk` est un composant d’installation. L’option `--component cppsdk` seule a laissé de côté `harfangConfig.cmake`, `harfangConfigVersion.cmake` et les en-têtes ImGui. L’installation complète de cette configuration dédiée les fournit.

Contrôler la présence de `install/cppsdk/cmake/harfangConfig.cmake`, des fichiers `cppsdkTargets*.cmake`, de `include/engine/scene_gaussian_splat.h`, de `include/extern/imgui/imgui.h` et des bibliothèques de la configuration demandée sous `lib/` et `bin/` du SDK. Conserver la révision du moteur, l’architecture, l’API graphique et la configuration avec chaque paquet.

## 2. Consommer le paquet installé

Exemple minimal réutilisable dans un répertoire de test indépendant. Le premier fichier est son `CMakeLists.txt`. Dans le futur viewer, remplacer la cible de test par celle de l’application.

```cmake
cmake_minimum_required(VERSION 3.26)
project(sdk_probe LANGUAGES CXX)
set(HG_CPPSDK_PATH "" CACHE PATH "Installed HARFANG cppsdk directory")
find_package(Threads REQUIRED)
find_package(harfang CONFIG REQUIRED COMPONENTS cppsdk
             PATHS "${HG_CPPSDK_PATH}" NO_DEFAULT_PATH)

add_executable(sdk_probe main.cpp)
set_target_properties(sdk_probe PROPERTIES
    CXX_STANDARD 14 CXX_STANDARD_REQUIRED YES CXX_EXTENSIONS NO)
target_link_libraries(sdk_probe PRIVATE hg::engine)
if(APPLE)
    set_target_properties(sdk_probe PROPERTIES INSTALL_RPATH "@loader_path")
endif()
install(TARGETS sdk_probe RUNTIME DESTINATION bin COMPONENT viewer)
install_cppsdk_dependencies(bin viewer)
```

La cible importée `hg::engine` transmet déjà les dépendances `hg::platform`, `hg::foundation`, `hg::imgui`, bgfx et Lua. La liaison avec cette seule cible a été vérifiée. Sur macOS, `hg::foundation` référence `Threads::Threads`. L’appel préalable à `find_package(Threads REQUIRED)` résout cette dépendance. Utiliser une configuration neuve lors d’un changement de SDK et vérifier que `harfang_DIR` désigne bien le paquet demandé.

Le fichier `main.cpp` ci-dessous permet de vérifier la lecture sans ouvrir de fenêtre.

```cpp
#include <engine/dear_imgui.h>
#include <engine/gaussian_splat_data.h>
#include <engine/scene_forward_pipeline.h>
#include <engine/trackball_controller.h>
#include <iostream>

int main(int argc, char **argv) {
    if (argc != 2) return 2;
    const auto result = hg::ReadGaussianSplatDataFromFile(argv[1]);
    if (!result.ok) {
        std::cerr << result.message << '\n';
        return 1;
    }
    const auto &data = result.data;
    std::cout << "ImGui " << ImGui::GetVersion()
              << " | source " << data.source_count << " | retained " << data.count
              << " | SH " << data.sh_degree << " | AA " << data.antialiased << '\n';
    return 0;
}
```

Depuis le répertoire contenant ces deux fichiers, définir `HG_CPPSDK_PATH` avec le chemin absolu de `install/cppsdk` et `MODEL` avec celui d’un HGS2.

```sh
cmake -S . -B out -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DHG_CPPSDK_PATH="$HG_CPPSDK_PATH" -DCMAKE_INSTALL_PREFIX="$PWD/package"
cmake --build out --verbose
cmake --install out --config Release --component viewer
./package/bin/sdk_probe "$MODEL"
```

Sur la machine de test, l’installation du consommateur a déployé `libglfw3.dylib` et `liblua54.dylib` à côté du binaire. La lecture a fonctionné après déplacement du paquet dans un chemin contenant des espaces et des accents. Le SDK de développement ne fait pas partie de la livraison utilisateur.

## 3. Distribuer les outils et les shaders séparément

La construction SDK ci-dessus laisse les outils existants intacts. Pour les reconstruire, utiliser **un autre répertoire CMake** avec `HG_BUILD_CPP_SDK=OFF`, `HG_BUILD_ASSETC=ON` et `HG_BUILD_GAUSS_SIMPLIFY=ON`. Avec les autres options minimales de l’étape 1, construire la cible `assetc` puis installer le composant `assetc`. Le moteur définit les dépendances vers `gsplatc` et `gauss_simplify_external`.

- **C++14 côté viewer.** Les exécutables `gsplatc` et `gauss_simplify` utilisent C++17. Le second se construit via un projet externe avec CMake 3.26 ou supérieur et OpenMP. Conserver la révision épinglée du fork, ses notices et le runtime OpenMP. Le premier assemblage des outils peut nécessiter un téléchargement.
- **Ressources.** Le producteur prépare un lot contenant `core/gaussian_splatting/*`, `core/shader/*.sh` et les programmes `imgui` et `imgui_image` avec leurs fichiers `_vs.sc`, `_fs.sc` et `_varying.def`. Conserver cette arborescence pour les inclusions relatives. Le modèle de préparation est `harfang3d/tools/package_gaussian_splatting.cmake`. Ce lot n’est pas livré automatiquement dans `cppsdk/`.
- **Construction du viewer.** Appeler `assetc -api MTL -platform osx assets assets_compiled` sur le lot préparé, en ajoutant les ressources propres au viewer. Sous Windows, utiliser `-api DX11 -platform windows`. Au lancement, monter uniquement les ressources compilées. Résoudre le paquet et les exécutables par rapport à l’application, indépendamment du répertoire courant.
- **Distribution.** Embarquer les shaders compilés et, pour les imports et optimisations, `gsplatc`, `gauss_simplify`, leurs dépendances et leurs notices. Vérifier le lancement des outils depuis le paquet final. Les convertisseurs résident dans `assetc/toolchains/host-…-target-…/`. Ne pas déduire leur présence de celle du seul binaire `assetc`.

Pour reproduire la réduction de référence sur la machine de développement, exécuter depuis la racine de l’espace de travail.

```sh
tools="$PWD/install/assetc/toolchains/host-darwin-arm64-target-darwin-arm64"
samples="$PWD/harfang3d/tutorials/resources/gaussian_splatting/source"
work="$(mktemp -d)"
"$tools/gsplatc" "$samples/plant.splat" "$work/plant.hgs" \
  --storage float32 --max-count 50000 --sh-degree 3 \
  --gauss-simplify "$tools/gauss_simplify"
printf '%s\n' "$work/plant.hgs"
```

Le profil équivalent dans un `.meta` de test est `profiles.default` avec `type = gaussian-splat`, `storage = float32`, `reduction = gauss-simplify`, `max-count = 50000`, `sh-degree = 3` et `normalize = false`. Pour un traitement direct de fichier, `gsplatc` évite de produire cette métadonnée. Il appelle le fork avec `--metric appearance --opacity-mode coverage --prune-threshold 0` et rétablit la provenance et l’anticrénelage lors du retour en HGS2.

## 4. Résultats des essais et limites

Contexte local de référence — HARFANG `b5b633f` (3.4.0), Studio `f81ee30`, FABGen `bbfd559`, Apple Clang 15, CMake 4.5.1, Ninja et Dear ImGui 1.87. Le SDK a été reconstruit en Release. Les outils de conversion proviennent de la distribution `install/assetc` déjà présente. Son réducteur annonce la version 0.2.0. HARFANG épingle le fork Astrofra `harfang-quality` à `ba1d478439ba9d50cb910310373a0c34f3224889`.

| Vérification réalisée | Résultat observé |
| --- | --- |
| Liaison du consommateur indépendant | Compilation en `-std=c++14`. Aucun chemin vers les sources du moteur ou de Studio dans les commandes de compilation et de liaison. Les appels à la surcharge Forward avec contexte gaussien ont été liés dans une unité de test complémentaire. |
| Ressources Metal | Compilation des shaders gaussiens et des deux programmes ImGui par `assetc`, sans erreur. |
| Houseplant, SPLAT SH0 | 113 648 → 50 000 splats. Les sorties HGS2 float32 de `assetc` et de l’appel direct à `gsplatc` étaient identiques octet par octet pour cet essai. |
| Saari, SPZ v3 SH3 | 1 307 339 → 50 000 splats. Le consommateur C++14 a relu l’effectif source, le degré 3 et l’anticrénelage actif. Ce test contrôle les attributs, sans conclure sur la qualité visuelle à ce budget. |
| Réducteur absent | Avec une cible nulle, même sortie que l’import intégral. Avec une cible de 50 000, erreur explicite et aucune sortie créée. |
| Réexport exploratoire du fork | Un PLY synthétique de 128 splats SH3 avec anticrénelage a été converti à cible 128, sans élagage. Après réimport, PLY et SPZ gzip v3 conservent l’effectif et le degré, mais perdent le drapeau d’anticrénelage. SPLAT revient en SH0, comme prévu. |

**Conséquence pour M5** — La version de sortie SPZ doit être contrôlée sur le fichier produit. La [documentation du format SPZ](https://github.com/nianticlabs/spz#file-format) décrit aussi la v4 avec Zstandard, incompatible avec le lecteur gzip v2/v3 de cette révision de HARFANG. Ajouter un cas de test dissymétrique avec rotations et SH non nuls pour détecter les inversions d’axes. Une simple relecture réussie ne valide pas la fidélité visuelle.

Les contrats sont vérifiables dans les en-têtes installés `engine/gaussian_splat_data.h`, `engine/scene_gaussian_splat.h`, `engine/scene_forward_pipeline.h` et `engine/dear_imgui.h`. Pour maintenir les paquets, consulter côté producteur `harfang/cmake/harfangConfig.cmake.in`, `tools/gauss_simplify/README.md`, `tools/gsplatc/cook.cpp` et `doc/doc/man.AssetCompiler.md`. Ces références documentaires ne sont pas des dépendances de compilation du viewer.

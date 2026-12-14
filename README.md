# fClient

Este es un launcher/cliente propio de DDNet con modificaciones propias, basado en **BestClient**.

## Modificaciones incluidas
- **Mapas Guardados (`🔖`)**: nueva pestaña en el menú principal e in-game para guardar, organizar, buscar y eliminar tus mapas favoritos.
- **Guardado rápido (`★`)**: botón en la barra superior mientras juegas en un servidor y comando de consola `bc_quick_save_map` para bindear a una tecla.
- **Etiquetas editables**: crea, renombra, elimina y filtra mapas por etiquetas personalizadas.
- **Especificaciones de mapas desde DDNet**: muestra nivel/categoría, estrellas, puntos, media de tiempo, mapper, finalizaciones y si ya lo finalizaste (con tu mejor tiempo y rango).
- **Auto-actualización desde Releases propias**: apunta directamente a las Releases de este repositorio (`qqaston/fClient-DDNet`) para Linux y Windows.

## Descargas
Descarga la última versión compilada para **Linux (`x86_64`)** o **Windows (`x86_64`)** desde la pestaña [Releases](https://github.com/qqaston/fClient-DDNet/releases/latest).

## Compilación local aislada (Podman)
```bash
podman run --rm -v "$(pwd)":/src:Z bestclient-builder cmake --build build --target DDNet
```

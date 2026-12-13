# R7: novedades del original para jugar entre amigos

Esta rama trae la 0.1.40.0 R4 6.0 del original y la deja en modo privado (`BT4_PRIVATE_ONLINE` en
`port/include/bt4_version.h`): el juego nunca se conecta a los servidores del original. Las salas siguen yendo por
el Worker `bt4-salas` (no hace falta redesplegarlo) y las actualizaciones por las releases y la clave de este fork.

## Comprobado en la nube (Linux)

- Compila y enlaza (`BT3_CC=clang64`, `BT3_SKELETON=1`).
- `port/tests/spectator`, `port/tests/mods`, `mac_package`, texturas, audio, paletas, Authenticode: pasan.
- `node port/matchmaking/test.mjs` y `cloudflare/tests`: pasan.
- `tools/review/tests`: fallan las mismas 13 pruebas que en la R4.7 del original, ninguna nueva.

## Checklist en el Mac (sin probar todavía)

- [ ] El menú online muestra: Sala de amigos, Crear partida, Unirse, Tag Team, Torneo, Perfil, Entrenamiento,
      Reglas online. No aparece la pantalla de iniciar sesión ni el panel de la clasificación.
- [ ] Sala de amigos: A entra y crea la sala; B y C entran sin código. Se juega un combate.
- [ ] Crear partida y Unirse con código funcionan.
- [ ] Torneo con 3 jugadores (crear desde el menú, con código).
- [ ] Z Warriors: crear un luchador en el editor y usarlo en un combate local. Comprobar si se comparte en la sala.
- [ ] Transformaciones nuevas (Goku Fin con poca vida, Jiren, Zamasu fusionado) y rueda de emotes (L1 quieto).
- [ ] Menú de Ajustes nuevo (Escape) y F1 → UI → Personalizar HUD.
- [ ] Tag Team local.

## No incluido (necesita los servidores del original)

Partida rápida, Ranked, Dios Tube, cuentas, tarjetas de perfil, chat de voz, Tag Team online y el Workshop
comunitario de Z Warriors. Las apariencias de BT3 del editor vienen en un paquete de datos que el original reparte
en su instalación base; este fork no lo publica.

# Sala de amigos: despliegue y pruebas

Nuevo botón "Sala de amigos" (primero del menú online). El primero que entra crea el lobby; los demás entran en él
sin escribir código. Solo afecta a los lobbies, no a Tag Team.

## 1. Worker `bt4-salas`

Redesplegado con `port/matchmaking/worker.js`. Probado contra el Worker real: crear la sala, recibir el mismo código,
entrar, ver al miembro, cerrar y crear una nueva. Para volver atrás: Deployments -> Rollback.

## 2. Publicar la versión del juego

La revisión R6 ya está preparada en `port/include/bt4_version.h`, `port/release/BT4_VERSION.txt` y `CHANGELOG.md`.
Pasos: commit, push de `mi-version`, tag `v0.1.39.5-R6`, esperar al workflow y publicar el
borrador. Ver `port/release/README.md`. El actualizador busca las releases de este fork
(`PORT_UPDATE_REPO`), así que la actualización llega sola a quien ya tenga la R5. Los 3 deben tener la misma versión.

## 3. Comprobado

- `node port/matchmaking/test.mjs`: todas las pruebas pasan, incluidas las 8 nuevas (con base de datos simulada).
- La consulta SQL nueva se ejecuta contra `schema.sql` en SQLite.
- `net_match.c` y `net_lobby.c`: revisión de sintaxis de clang con `-Werror=implicit-function-declaration`, sin
  errores ni avisos nuevos. `port_tbo.c`: revisión de sintaxis con los avisos desactivados. `online_language.c`: sin
  errores.
- `cloudflare/lobby.js` tiene el mismo cambio y pasa las mismas pruebas; `cloudflare/tests` pasa.
- `tools/review/tests`: 100 pruebas, 2 errores (`test_online_authority`, `test_potara`) que fallan igual sin el cambio.

## 4. Sin comprobar

- Compilar y enlazar el juego completo.
- El menú en pantalla (7 botones).
- La conexión real entre jugadores a través del Worker desplegado.

## 5. Checklist en el juego

- [ ] El menú online muestra 7 opciones y "Luchadores en línea" no se solapa con la última.
- [ ] Jugador A pulsa "Sala de amigos": se crea la sala.
- [ ] Jugadores B y C pulsan el mismo botón: entran en la sala de A sin código.
- [ ] Se juega un combate (dos luchan, el tercero observa) y se vuelve al lobby.
- [ ] Un jugador sale y vuelve a entrar con el botón.
- [ ] A cierra la sala: B pulsa el botón y se crea una nueva.
- [ ] A cierra el juego de golpe: esperar 30 segundos y pulsar de nuevo; se crea una sala nueva.
- [ ] Dos pulsan a la vez: acaban en la misma sala.
- [ ] "Crear partida" y "Unirse" con código siguen funcionando.

## Limitaciones

- Cualquiera que tenga esta versión del fork y pulse el botón entra en la misma sala. El dueño puede expulsarlo.
- Si el dueño sale, la sala se cierra para todos (como en cualquier lobby).
- Si el dueño pierde la conexión más de 30 segundos, el siguiente que pulse crea otra sala.
- La traducción al portugués del botón no está incluida.

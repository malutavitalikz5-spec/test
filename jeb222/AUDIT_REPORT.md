# VENOM / jeb222 — аудит можливих поломок

Дата: 2026-12-13. Гілка: `venom-ui` @ `2c0735a`. Охоплення: конфіг збірки
(`estra.vcxproj`), ядро пам'яті (`core/memory.hpp`), схеми/патерни, хуки,
конфіги, чейнджер, рендер-харнес. Правок у межах цього аудиту не вносилось.

## Збірка

### B1. Toolset v145 + SDK 10.0.26100 — не VS2022 «з коробки» (висока)
`estra.vcxproj` вимагає `<PlatformToolset>v145</PlatformToolset>` і
`WindowsTargetPlatformVersion 10.0.26100.0`. У Visual Studio 2022 toolset — **v143**;
v145 — це новіший toolset (VS 2026). На чистій VS2022 збірка впаде з MSB8020
("platform toolset not found"), а SDK 26100 може бути відсутній навіть у живій
VS2022. Фікс на вибір: поставити v145-компонент, або опустити проєкт на
v143 + доступний SDK.

### B2. Конфігурацій лише дві (низька)
Є тільки `Release|x64` і `Development|x64`. Конфігурації `Debug|x64` немає —
якщо вибрати її зі списку, VS створить/посиплеться. Обидві використовують
`/MT` (`MultiThreaded`) — статичний CRT, для інжекту нормально.

### Перевірено — чисто
- 209 записів ClCompile/ClInclude у vcxproj — **0 відсутніх файлів**.
- Залежності на місці: `deps/phnt`, `inline-syscall`, `lz4`, `xorstr.hpp`,
  `zydis`, `safetyhook` (vendored amalgamated), `xdraw`, `nlohmann`.
- Нерозв'язані quoted-include знайдені тільки в `deps/` під `#ifdef`-гардами
  (`imgui_user.h`, `Zydis.h` через `__has_include` тощо) — першопартійний код чистий.
- PCH не використовується (немає PrecompiledHeader у конфігах) — зайвого ризику немає.

## Рантайм: де може крашити

### R1. `memory::call` без SEH — головна системна вразливість (висока)
`core/memory.hpp:84-96`: перевіряється тільки `address != 0`, сам виклик не
обгорнутий. Якщо патерн після оновлення CS2 знайшов **не нуль, а чужу адресу**
(зсув функції) — краш на місці виклику. Те саме фінальний стрибок у
`call_vfunc` (рядки 99-123): читання vtable безпечне, а сам дзвінок — ні.
Нульовий патерн безпечний, битий-ненульовий — ні.

### R2. Голі `memory::read<T>` / memcpy у бойові системи (висока)
Кількість сирих читань: combat 168, misc 127, visuals 98, game 83, при цьому
у `features/combat` і `game/prediction.cpp` — **0 блоків `__try`**. `prediction.cpp`
ще й пише/читає структури гри голим `memcpy` (`state_guard::save_raw/restore`).
Якщо пешка звільнена між кадрами або підоб'єкт нульовий — AV. Частково
рятує кеш `systems::g_local` і `is_valid_address` у новому коді, але старі
системи (аім, предикшн, балістика: 19 незахищених викликів у `ballistics.cpp`)
живуть на чесному слові.

### R3. SCHEMA-miss = 0, кешується назавжди (висока/середня)
`game/schemas.cpp` повертає 0 при будь-якому промаху (немає класу/поля,
`schema_system` ще не ініціалізований). Наслідки `base + 0`:
- читання → повертає вказівник vtable як дані (тиха логічна корупція);
- `safe_write` → пише прямо у vtable (**тиха корупція, краш буде пізніше і в іншому місці**).

Інвентар здебільшого перевіряє `if (!offset)`, combat/misc — часто ні.
Окремо: результат SCHEMA/PATTERN лежить у function-local `static` — якщо
перший виклик станеться до `globals::initialize()` (де сетиться
`schema_system`), нуль зак кешується на весь процес. За порядком ініту в
`main.cpp` (config → ... → globals → previews → econ → hooks) це малоймовірно,
але крихко.

### R4. Макрос CONVAR без перевірки (середня)
`game/game_addresses.hpp`: `addresses::globals::cvar->find(hash)` — без
null-перевірки cvar і з тим самим static-кешем. ~23 місця використання.
Ранній виклик до ініціалізації = AV + отруєний кеш.

### R5. Виклик `std::stoi` у полі seed — краш від користувача (середня)
`ui/menu/tab_loadout.cpp:647`: `std::stoi(this->m_buf)` без try. Очистити
поле seed і натиснути Enter → `invalid_argument` → виняток летить через
`g_menu.draw()` у Present-хуку (`ui/dx11_ctx.cpp:119`, без try) → гра падає.
Це реальна поламана кнопка, відтворюється руками.

### R6. Auto-accept / Panorama vfunc 77 досі в коді (середня)
`features/misc/tweaks.cpp` `do_auto_accept()` — та сама ін'єкція, що давала
V8-краш на скріншоті. Дефолт тепер `false`, але старий сейв із `true`
підніме її знову. Якщо вмикати вручну — ризик крашу лишається.

### R7. `gloves_swap.cpp` — 8 голих викликів, 0 `__try` (низька, ймовірно мертвий код)
`g_gloves` не має викликів у жодному `.cpp` (grep порожній) — схоже, шлях
недосяжний, тому ризиком де-факто не є. Варто видалити або підтвердити.

### R8. Econ-catalog: 13 викликів без захисту на ініті (середня)
`features/inventory/econ_catalog.cpp` ініціалізується при старті; биті
патерни там = краш на інжекті, ще до меню. Чейнджер після фіксів
(`2c0735a`) по apply-шляху закритий, але catalog — окремий вхід.

## Перевірено — чисто
- `audio_deck.cpp` substr за `find(" - ")` — під npos-гардом.
- Десеріалізація скінів: `stoi` і `val.value(...)` всередині `try/catch(...)`
  (`core/settings.hpp:1258-1302`); увесь конфіг декапелюється під
  `catch(...)` у `deps/config.hpp`.
- `windows_media` воркер: guard від повторного старту треду (`s_running.exchange`),
  join у shutdown.
- VEH-діагностика (`core/main.cpp:153`): після логування повертає
  `EXCEPTION_CONTINUE_SEARCH` — нічого не ковтає мовчки.
- Вивантаження: `perform_teardown` + `FreeLibraryAndExitThread` є; але чи
  зупиняє teardown **усі** треди (profiler flush thread) — до кінця не
  верифіковано, лишається підозра на краш при unload.

## Підсумок: що чинити першим
1. **B1** — toolset/SDK під VS2022, інакше збірка не стартує.
2. **R5** — `stoi` у seed (5 хвилин, відтворюваний краш).
3. **R1+R3** — SEH-обгортка в `memory::call`/`call_vfunc` або централізовано,
   і перевірка SCHEMA==0 у combat/misc записах. Це закриває більшість
   «крашить після оновлення гри».
4. **R2** — точково предикшн/балістика/аім.
5. **R6** — вирізати auto-accept або лишити тільки під явним попередженням.

## Оновлення 2026-12-13 — оффсети / хуки / сигнатури

Звірено з a2x/cs2-dumper (client.dll, 542 класи, дамп від 2026-11-12, build 14197):

- **SCHEMA**: 251 пара клас+поле. Знайдено і виправлено 2 перейменування: `CBaseEntity/m_nActualMoveType` → `C_BaseEntity` (air_control.cpp), `CPlayer_MovementServices/m_bDucking` → `CCSPlayer_MovementServices` (weapon_ctrl.cpp).
- **8 полів зникло з дампу** (prediction: m_angShootAngleHistory, m_vecThrowPositionHistory, m_vecVelocityHistory, m_nButtonDownMaskPrev, m_gtLastTimeInAir, m_gtLastTimeOnStaticWorldGround; econ: CPlayer_ViewModelServices/m_hViewModel, C_BasePlayerPawn/m_pViewModelServices). Замін у дампі немає — усі 12 місць збереження стану в prediction.cpp та fallback у econ_inventory.cpp обгорнуто в перевірку `offset != 0`, щоб офсет 0 не знімав/не перезаписував початок об'єкта (vtable).
- **Інтерфейси**: усі 15 рядків `INTERFACE_(...)` присутні в актуальному interfaces.json — змін не треба.
- **schemas.cpp**: додано перевірку `schema_system != 0`, читання полів переведено на safe_read.
- **Сигнатури (хуки)**: 64 підписи в patterns.hpp замінено на актуальні з velocity-cs2-fixed @ e3ff6051 «Fix 16 broken signatures against the current game DLLs» (2026-11-17) + подальші правки до HEAD fc6e220b. Семантика резолвера (`*`, `>`, `~`, `+N`, `??`, пробіли) у jeb222 і vel ідентична, виклики однакові (spot-check prediction_setup_move). Підписи, яких у vel немає (33 шт. — econ/visuals специфіка jeb222), залишено без змін.
- Не перевірено (немає бінарника гри в workspace): чи резолвиться кожен підпис у живій CS2 — перевіряється збіркою і логом `[error] global address not initialized | <name>` при інжекті.

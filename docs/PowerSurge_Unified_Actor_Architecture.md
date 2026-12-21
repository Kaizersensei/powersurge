# PowerSurge — Unified Actor Architecture & Editor Design

**Design handout | 20 December 2026 | Consolidated design direction**

Audience: engine developers, Codex implementation agents, editor designers and Wiki maintainers.

## 1. Purpose, authority and scope

PowerSurge provides gameplay mechanisms, not mandatory gameplay conventions. Densetsu is the editable reference implementation: its templates may be modified, replaced or omitted. A creator should be able to build ordinary gameplay using structured editor controls and reusable SurgeScript templates without writing code, while experts retain unrestricted access to scripting and extension mechanisms.

This handout consolidates the Actor Standards Research Brief and subsequent design decisions. Later creator decisions supersede earlier brief assumptions, notably fixed player inventory and character progression ownership. It is a design reference, not a verified inventory of the current codebase or a fixed serialization schema.

- **Required direction:** explicitly agreed design contracts and scope boundaries.
- **Reference configuration:** editable Densetsu examples, not mandatory engine behavior.
- **Recommended practice:** proposed implementation and validation practices; reconcile with working code before adoption.
- **Deferred:** future capability, not a dependency of the first implementation.
- **Unverified:** existing implementation claims requiring source inspection and runtime tests.

Single-player comes first. Gameplay remains strictly 2D side-view; visual depth must not introduce another movement axis. Belt scrolling and top-down locomotion are outside current scope. Prefab research remains separately paused. Do not introduce multiplayer, taming or full mount systems as prerequisites.

## 2. Architectural layers

| Layer | Responsibility |
|---|---|
| Native engine | Rendering, animation playback, input devices, collision, physics, audio, resource and world services; efficient reusable primitives. |
| SurgeScript | Reusable gameplay modules, rules, reactions, conditions, custom mechanics and expert extensions. |
| Authored data | Definitions, classes, templates, parameters, associations, event commands and resource references. |
| Editor | Shared record editing, specialized workspaces, visual event authoring, validation and diagnostics. |

Very little to no authored gameplay should reside in the binary. Prefer reusable SurgeScript modules over hard-coded Densetsu rules. This is not a mandate to rewrite working native systems: assess existing responsibilities, performance and interoperability first. UI controls configure or invoke the same functionality used by scripts, not a parallel gameplay implementation. Arbitrary script round-tripping is not required. Registered script functions should expose typed parameters, return types, descriptions, units and side-effect information to appropriate editor surfaces and the debug console.

## 3. Actor identity and lifecycle

An actor is an addressable world entity capable of action or reaction under predefined or dynamic rules. It need not be living, intelligent, mobile, visible or player-controlled. A lightbulb and a boulder are as valid as a playable character.

| Term | Contract |
|---|---|
| Actor definition | Reusable authored configuration. |
| Actor instance | Individual live runtime representation. |
| Character | Character identity and associated gameplay data, distinct from a runtime instance. |
| Player | Participant, distinct from controlled actor and data ownership. |
| Placement | Authored level occurrence, not a live instance. |
| Spawn request | Request to instantiate or restore a source with initial parameters. |
| Resource | Referenced asset or reusable data, not an actor merely because it is used by one. |
| Component | Functionality without necessarily independent actor identity. |

Every actor has identity, world presence, health/integrity, lifecycle and common state semantics, property access and an action/reaction interface. Health is mandatory even for indestructible objects; permission to receive damage or die is separate. Other gameplay functionality is modular. No fixed RPG stat set is mandatory.

### Lifecycle vocabulary

| Term | Meaning |
|---|---|
| idle | Default inactive action state. |
| hurt | Reaction state; damage need not always interrupt or enter hurt. |
| die | Transitional death state. |
| dead | Persistent dead or nonfunctional state. |
| kill | Operation initiating death. |
| revive | Operation restoring an actor from death. |
| spawn | Instantiate an actor in the world. |
| despawn | Remove from active world presence, regardless of health. |
| respawn | Reintroduce according to reset or recovery rules. |
| restore | Reconstruct an existing logical identity from retained data. |
| destroy | Dispose of runtime instance/resources. |
| forget | Proposed explicit removal of retained persistent record. |

Death is not destruction or removal. A lightbulb can lose its health, enter die, stop emitting light, enter dead and remain visible and persistent. Missing death animation may complete the transition immediately. Health restoration and revival are distinct operations. Exact health boundary and transition rules must be explicit, including indestructibility, repeated fatal hits and missing-state fallback. Names above describe semantics; map native SurgeScript terms before renaming APIs.

## 4. Composition, classes and property ownership

Separate the entity from its capabilities, conditions, associations and optional functionality. Readable vocabulary: `isSomething` queries state or identity; `canSomething` describes capability/permission; `mustSomething` expresses a requirement or condition; `hasSomething` describes possession or association. These are semantic conventions, not a requirement to duplicate native APIs or store redundant booleans.

| Concept | Responsibility |
|---|---|
| Module | Reusable functional implementation or authored composition of existing operations. |
| Functional template | Editable configuration of one or more modules. |
| Class template | Inheritable actor configuration. |
| Family | Shared nature/classification; not automatically a class inheritance tree. |
| Faction | Affiliation and configurable relationships. |
| Team | Operational allegiance. |
| Role / tag | Contextual function / arbitrary classification. |

Creators can author reusable modules through the editor, e.g. flammability combining ignition temperature, fuel, conditions, periodic damage, flame presentation and events. A lightbulb combines `breakable-persistent` and `lightsource-conditional`; neither is a mandatory actor archetype. Module dependencies, conflicts and removal consequences must be visible.

Class inheritance example: Enemy → Boss → Boss Level 1 → Temple Guardian. Shared critical bonus or defense may be defined at an ancestor, with individual and level-instance overrides. Recommended resolution: definition defaults → ancestor classes → child class → actor definition → placement/spawner overrides → restored persistent values where applicable → runtime modifiers. Keep runtime effects separate from authored values. Single-parent inheritance and nearest explicit override are initial recommendations, not settled storage constraints. Show effective value, declaring owner and override source; reset restores inheritance rather than copying a default.

Stable definition IDs, not display names, identify properties. Distinguish declaring owner from value owner. Rename must not break references; removed or incompatible definitions must produce visible unresolved references and migration diagnostics. Do not silently drop unsupported fields or overrides.

## 5. Statistics, resources, progression and items

Creators define statistics, their consumers and formulas. Attributes consumed by engine services and calculated statistics must have explicit contracts. Provide editable Densetsu defaults such as base/max health, base speed, speed multiplier, base defense and damage-type modifiers. Neutral defaults are recommended; no universal strength/dexterity/luck model. Example formulas (illustrative): maxHP = baseHealth + vitality × 5 + equipmentHP; visibility = ambientLight × exposure × visibilityMultiplier; critical chance = baseCriticalChance + criticalBonus.

Statistics may be direct, derived, contextual or event-accumulated. Separate base, effective, earned and temporary values. Presentation is independent: a visibility or critical bonus statistic can remain hidden with no counter. Define type, units, range, default, formula, consumers and optional UI formatting. Validate dependencies and cycles; evaluate on relevant changes or configured schedules rather than every formula every frame. Modifier order, clamping, rounding and max-health change policy require explicit contracts.

Health is mandatory; all other consumable resources are creator-defined and optional. Resource templates may include current/max values, regeneration, depletion and recovery. Ownership of inventory, currency, equipment, progression, reputation and quests is configurable, not universally player- or character-owned. Games may omit currency, carrying, experience or progression entirely. Barter or item-based currency are valid.

Abilities may be innate, learned, equipment-granted or temporary; disabling/removing one grant must not inadvertently remove another valid grant. Support optional usage tracking and proficiency. Creators define progression and rewards using reusable effects, conditions and events; XP for defeating enemies is merely a template. Any milestone, action or timer may award any configured reward. Avoid duplicate reward application.

Densetsu inventory reference: simple grid, one item or stack per slot. Other storage models (weight, volume, slot rules, spatial packing) are welcome, independent of presentation. Nested containers are not a confirmed requirement. Item definitions, inventory instances/stacks, equipped representations and world actor representations are distinct but linked. Items can have world states and actions, durability and individual overrides; stack only compatible instances. Pickup, equip, draw, unequip, drop, throw and break must preserve relevant identity and ownership. Equipment slots are data-driven with attachment, compatibility and modifier rules.

## 6. Actions, events, conditions and effects

An action is executable gameplay; an ability grants availability; an input or AI request asks for execution; a condition gates it; a state describes its phase; an animation presents it; an effect changes the world. An event reports occurrence; a trigger starts evaluation; a reaction responds; a modifier changes an evaluated value; a sequence orders operations.

Recommended common execution flow: request or stimulus → source/target/context resolution → requirements and filters → action scheduling/commitment → effects and state changes → events and results. Player, AI, script and event providers use the same operations. A door's Open action need not be duplicated for each provider.

Expose EasyRPG-inspired event command lists, nested branches, waits, conditions, comparisons, formulas and actor references. Each command uses a typed parameter form and registered SurgeScript operation. Example: On actor spawned → wait Self.MaturationTime → if isAlive → enter Mature → play animation → detach → enable gravity. Avoid a separate visual language that duplicates SurgeScript semantics.

Effects should cover health, statistics/modifiers, state requests, forces, transforms, presentation, lighting, audio/noise, lifecycle, inventory, abilities, relationships, events, world variables and script calls. Target selectors may include self, instigator, owner, parent, children, contact, hit volume, area, nearest, linked actors and groups, with filters. Missing module/target requirements must be diagnosed, not silently ignored.

Define action priority, commitment, cancellation, interruption, queues, combo/input gates, cooldowns, charges, repeat/debounce and cost timing. Cancellation cleans up temporary restrictions without automatically undoing committed effects. Fatal hits must not trigger repeated death/reward chains. Event chains need cycle/reentrancy safeguards and traces. These are recommended implementation contracts, not fixed algorithms.

Damage is distinct from attack, force, hurt and interruption. Support configurable damage types, multi-component effects, outgoing/incoming filters, immunity, healing and reactions. Illustrative calculation: max(0, baseDamage − defense) × typeMultiplier × criticalMultiplier. Creators may replace it. Status effects can combine duration, tick interval, modifiers, presentation and removal conditions; define stacking, source, refresh and persistence policies. Example Burning: periodic fire damage, defense modifier, flame attachment, removal in water.

## 7. Input, control and interaction

Logical input vocabulary is entirely editable. Attack can be renamed Action and assigned unrelated behavior; Jump may be removed even in a platformer. Separate physical bindings, logical inputs, reusable command recognition and actor-specific action assignments. The same directional sequence can produce a Hadouken for one actor and a Tiger Flame for another. Support press/release, hold, repetition, simultaneous inputs, sequences, directional/facing context and analog thresholds as appropriate.

Any compatible actor may receive player control; no special playable class is necessary. Player, AI, scripted and cutscene control providers request actions according to available states and capabilities. Control ownership is distinct from data ownership. Existing shared player/enemy control prototypes should be inspected.

Actors or events advertise interactions; proximity and conditions qualify them; UI presents prompts; initiating the interaction activates its input context. Example: approach fishing spot → show Fish → press Action → activate Fishing context → cancel → restore prior context. Contexts are editable; stack/overlay resolution is recommended. Nearby advertisements must not unexpectedly remap controls.

Nearest qualifying target is the default interaction strategy. Level designers are responsible for avoiding inappropriate trigger overlap and respecting trigger distances. Densetsu reference: duck to collect floor items; use Action for items above waist level. Runtime-spawned overlaps still require deterministic handling. Actors may expose multiple contextual interactions. Auto-targeting and other assistance should reuse the same request, condition and target mechanisms rather than duplicate abilities.

## 8. Movement, physics and collision

Movement profiles are reusable records; statistics modify effective parameters and capabilities govern available traversal. A fish cannot walk merely because a walking animation exists; a human cannot fly without appropriate functionality. Support intentional, reactive, physical, inherited, scripted and instantaneous displacement as applicable. `canMove` need not imply immunity to external force.

Maintain one authoritative movement owner per actor at a time. Explicit handoffs during actions/reactions/states are required: e.g. normal controller → knockback/physics → recovery → normal controller. Do not assume Box2D controls players. Preserve native platform controller and `.physics` profiles where appropriate. Validate gravity, terrain contacts, moving platforms, one-way surfaces and safe authority transfer.

Collision purposes and categories are user-defined and independent of families/factions/classes. Physical, attack, hurt, interaction, detection, traversal and trigger volumes may use different filters. Named volumes support actor defaults and animation/frame overrides. Multiple hurtboxes may route damage differently. A ghost may ignore physical walls yet remain detectable or vulnerable to selected attacks.

Traversal combines authored objects (rope, bar, ladder), automatic geometry detection (ledges) and configurable context-sensitive sensors. Existing implementations should be preserved and reconciled. Navigation must respect actor traversal capabilities; route planning is not a second movement authority. Rendering depth has no gameplay movement dimension.

## 9. States, animation and audiovisual presentation

OpenBORStats integration is the specialized state/animation authoring foundation, complemented by the redesigned EasyRPG-inspired database. Do not assume full OpenBOR VM compatibility. Frame-driven authoring is the primary precision mechanism for animation-dependent gameplay; artists and developers are responsible for timing. Nonanimated actors and event/timer operations must still function. No separate general-purpose cinematic timeline is required.

Support reusable animation definitions, inheritance, sprite substitution, frame timing, loop points, transitions, orientation/flips, image points, volumes and action markers. Individual overrides remain possible. Shared animation configurations can serve different compatible spritesheets. Frame-level operations and synchronized markers must remain explicit when assets change.

Provide a searchable state dictionary with actual and related terms, contextual associations and deterministic fallbacks. Example proposed chain: Wade → Walk → Idle when the requested animation is absent. Show requested state, selected animation, association and reason. A visual fallback never grants a missing movement capability or changes lifecycle semantics. The exact dictionary and fallback rules require reconciliation with native states. Extensive conditional animation variants are low priority.

Support synchronized sprite layers (body, hair, clothing, armor), independent body regions (torso/legs), and attached representations (weapons, held/worn objects, effects). Provide authoring and preview surfaces for grappling and synchronized actors at frame level. Engine manages attachment position, rotation, scale and actual equipment frame selection. Inspect documented prototypes before prescribing integration. Sprite generator integration is future work.

Use reusable material/event response profiles with actor overrides: wood impact, metal clang, sparks, surface-dependent footsteps, break effects. Footwear, surface and movement intensity may inform selection. Audio playback and gameplay noise emission are separate; volume settings must not change AI detection. Lighting and other presentation can influence gameplay only through explicit providers/consumers.

## 10. Actor relationships, assemblies and perception

Composition is not inheritance. A chandelier may contain independent bulb actors with their own health and definitions. Distinguish organizational parent, spatial attachment, ownership, equipment slot, control delegation, dependency, physical constraint, membership and reference. One relationship does not automatically imply another. Named attachment points can have frame overrides; configure inherited transform, facing, visibility, velocity, simulation and lifecycle behavior explicitly. Detaching need not despawn. Validate cycles and conflicting spatial authorities.

Multipart health may be independent, forwarded, shared or conditionally routed; exact damage forwarding must avoid double counting. Functional dependencies (power, fuel, engine, arm) are not necessarily death. Rider and mount may have separate health and control responsibilities; future mount implementation is not a prerequisite. Assemblies/prefabs remain separately scoped.

Families, factions, teams, roles and tags remain independent classifications. Relationships may be directional and configurable; hostility does not automatically permit attacks. Recommended inspectable precedence includes defaults, family/faction rules, personal and temporary overrides; exact team priority remains open. Example sanctuary: hostile actors may be unable to attack. Avoid hard-coded Densetsu political relationships.

Perception is optional and separate from AI. Model stimulus emission → detection → recognition → decision. Vision may use range, angle, occlusion, target visibility and observer sensitivity. Hearing uses gameplay noise intensity, category, source and attenuation, independent of audible playback. Other senses are extensible. Distinguish actual world truth from observations, last known position, confidence, perceived affiliation and optional memory. Awareness can be a custom accumulating/decaying statistic with thresholds. AI may request actions through ordered conditional behavior rules or custom scripts; no mandatory behavior tree. Use commitment, decision intervals, hysteresis and rejection/retry policies to avoid loops. Communication is explicit, not omniscient shared knowledge.

## 11. Spawners, world integration and persistence

Spawners are established level elements generalized beyond player entry. They instantiate any supported source under defined conditions and may override starting parameters. A spawner need not itself be an actor. Source options may include fixed definition, selected/current character, conditional or weighted source, assembly (when supported), persistent identity or parameterized request. Levels must not hardcode a player character.

Spawner configuration covers source, activation, placement, initialization, population and lifecycle. Distinguish quantity per activation, active instances, living instances, total spawned, activation count and replacement timing. Corpses can count as active but not living. Spawn provenance, population membership, ownership and persistent identity are separate.

### Ownership-aware overrides (required)

Spawners can override only parameters already declared and eligible for overriding on the spawned source. They must never create arbitrary new actor variables or silently discard invalid overrides. Group parameters by declaring owner and stable ID, not display name. Show type, units, default, effective value, source and eligibility. Example:

| Declaring owner / ID | Source | Default | Shared override | Individual override |
|---|---|---:|---:|---:|
| Fruit / maturation | Pear | 30 s | 45 s | — |
| Fruit / maturation | Apple | 60 s | 45 s | 70 s |
| Explosive / maturation | Explosive | 10 s | Not applicable | — |

Pear resolves to 45 s, Apple to 70 s, Explosive remains 10 s. Shared Fruit override applies to compatible inherited definitions; individual overrides take precedence. Family-scoped bulk editing of independently declared compatible parameters must be explicit, never name-only matching. Revalidate on source, class, module or type changes. Unresolved overrides remain visible. Use the same ownership-aware inspector in class, actor, level, spawner and debug workflows.

### Persistence and reconstruction

Save selected gameplay values rather than the entire live level. Runtime IDs differ from stable logical IDs for reconstructable entities. Three bulbs may share a definition while only one retains a broken state. Restore persistent values rather than reapplying initial spawn defaults. Store authored-world differences and explicit removal/migration records, not raw pointers, animation frames or physics internals. Distinguish transient, level-session, world-session, checkpoint, durable save and optional profile scopes. Ownership and persistence are configurable by value.

Temporary checkpoints expire on unload; previous permanent checkpoints may remain eligible across travel. Separate activation, respawn, durable save and reconstruction. Checkpoint policies must maintain consistency between related rewards, inventory and enemy state to prevent duplication. Example: a checkpoint restores player health and enemy state while a permanently broken bulb remains broken; treasure must not be duplicated.

Recommended transition sequence: validate destination/requirements → capture retained state → resolve traveling entities and relationship policies → unload/suspend origin → load destination and persistent differences → resolve entry spawner → restore/instantiate → resume. Define failure handling, obstruction/retry, missing references, duplicate logical IDs and stale actor/audio/event cleanup. Equipment, companions, mounts and other attachments require explicit travel policies where supported.

Environment providers may include light, weather, temperature, terrain, water, time, acoustics, location and proximity. Typed variables have explicit owner, scope, lifetime and persistence. World/region/level/zone/local influences may override, blend or accumulate. Simulation policy separates rendering, animation, physics, AI, perception, timers and events. Offscreen does not mean nonexistent; sleeping actors remain addressable. Profile before imposing budgets; avoid tunneling or lost events during reduced simulation. Time-domain policies and unloaded-world simulation are further design work, not current prerequisites.

## 12. Editor UI/UX and authoring workflow

The existing EasyRPG-inspired database is pending general redesign. Centralized record browsing and task-oriented actor workspaces coexist on shared records and drafts. OpenBORStats-style specialized editing should be integrated rather than recreated as disconnected tooling. Godot and other established engines provide useful layout conventions. Preserve working editor workflows; do not mandate a new docking framework. Soft-coded editable UI is planned but not prioritized.

| Surface | Required design direction |
|---|---|
| Database | Searchable reusable definitions, classes, modules, stats, resources, abilities, items, actions, effects, events and other applicable records. Organization is not a fixed storage schema. |
| Actor workspace | Identity, health/lifecycle, active modules, stats, states/animations, actions/reactions, attachments and relevant behavior. Hide unusable controls by default. |
| State/animation editor | Sprite/frame browser, viewport, playback, frame properties, named volumes, points, synchronized actor/equipment preview and fallback inspector. |
| Event editor | EasyRPG-style command list, typed parameter forms, nested branches, conditions and registered script operations. |
| Level/spawner inspector | Source selection, activation, placement, population, owner-grouped overrides, resolved values and diagnostics. |
| Reference controls | Context menu to open/edit original record, inspect ownership or create/reset applicable local override. |
| Debug | Entity/spawner picker, global mode, command browser, typed parameters, descriptions, results and runtime inspection. |

Shared controls: searchable typed resource pickers; stable references; source/effective value display; explicit inherited/local status; reset override; contextual validation; dependency inspection; undo/redo; shared drafts; clear save/discard behavior. Import/export must preserve unsupported fields and report dependencies; review licensing/interoperability before adopting upstream code. No silent rewriting of authored data.

Creator workflow: create or duplicate template → compose modules → configure properties and class overrides → author states/animations/actions → validate → place/spawn → test → save → diagnose. Beginners and experts use the same data model. Prefer editable Densetsu examples over rigid wizards; wizards only after workflows are battle-proven. Contained editor-specific test scenes are mid-to-long-term goals, not mandatory initial deliverables. Frame previews and existing test scenarios should be retained and improved where useful.

Visual acceptance: coherent panel hierarchy, readable labels, contextual controls, predictable navigation, consistent spacing and selection states, clear original-versus-override operations. Coding agents must not improvise incompatible UI conventions. Detailed layout measurements and interactive mockups are separate design work; this handout specifies behavior rather than pixel-perfect screens.

## 13. Early debug and observability

Build debug tooling early. Provide direct console and searchable command browser with accurate explanations, typed parameters and consequences. Select any relevant actor (including dead or invisible), spawner or global scope; issue registered functions directly. Global controls should include applicable timescale, weather and world settings with or without typing commands. Use the same runtime operations as gameplay; explicit bypass mode only where supported. Runtime edits must not silently become authored changes.

Expose effective properties and their source, current state/action, authority, targets, active modifiers, perception/awareness, behavior decisions, spawn history, persistence and rejected requests. Provide results/history and meaningful failure reasons. Useful diagnostics include why an attack failed, why an animation fallback was selected, why a spawn was rejected and why an AI rule won. Pause/resume/step and overlays are recommended where supported. Debug commands for spawn/restore/despawn, checkpoint, relationships and world settings should be registered rather than implemented as separate gameplay systems.

## 14. Reference configurations

These are conceptual examples, not file formats or claims of implemented records.

| Actor | Composition | Example behavior |
|---|---|---|
| Lightbulb | Core health/lifecycle + breakable-persistent + lightsource-conditional | HP 1; damage initiates die; emission disabled; dead sprite remains; persistent broken state. |
| Boulder | Core + dynamic physics + contact reaction | Sufficient external force causes rolling; no intentional locomotion required. |
| Michio | Core + locomotion + combat + control + equipment + optional progression | Input requests action; profile governs motion; frame hit volumes apply effects; character can be swapped. |
| Ninja enemy | Enemy/Ninja class + locomotion + combat + optional perception/AI | Detects stimulus, selects action, receives damage, awards configured reward once. |
| Fruit | Fruit class + maturation parameter + attachment + timed reaction | Pear 30 s, Apple 60 s; spawner can override shared or individual values; mature fruit detaches and falls. |

## 15. Scope and implementation guidance

| Status | Features |
|---|---|
| Early foundation | Actor contracts, shared records/ownership, native/script interoperability, debug console, existing state/animation and movement integration, basic spawner and single-player validation. |
| Deferred | Sprite generator integration; gameplay package import/export; contained editor-specific test scenes; creation wizards after workflow validation; soft-coded UI; extensive conditional animation variants; multiplayer and future specialized mechanics. |
| Outside current scope | General-purpose cinematic timeline, belt-scrolling/top-down movement, prefab implementation under this assignment. |

Recommended audit order: actor runtime and SurgeScript bindings → database/drafts/IDs → early debug → modules/inheritance → state/animation → actions/effects → movement/collision → input/control → world/spawners/persistence → gameplay services → editor integration. This is a dependency-oriented recommendation, not a schedule or instruction to rewrite working systems.

### Existing evidence to reconcile (from the research brief, not freshly verified)

- `src/bor/bor_core.h` and related `src/bor/`: bounded BOR-inspired model/animation/frame/live state/action adapter; not complete OpenBOR VM. Map free/action, pain, fall/rise, grab/grabbed, dead, dash, wall-jump, ledge/climb, roll/guard, pole/ladder/bar and evade to semantic contracts rather than making them mandatory.
- Native platform controller and `.physics` profiles: verify actual movement consumers and authority; do not assume Box2D player control.
- Existing RPG services: brief reports inventory, stats/progression, learned grants, rewards and item effects; verify actual coverage and adapt ownership direction without unnecessary rewrite.
- Existing editor/database/placement: brief reports shared drafts and selected bindings, incomplete actor-specific editing and spawn-template catalog. Verify current revision before treating this as current status.
- BORStats/OpenBOR, EasyRPG, Godot/C2 prototypes and sprite/explosion generator studies: reference workflows, not runtime proof. Creator reports torso/legs prototype, attachments, shared player/enemy control, rope/bar/ladder and automatic ledges; inspect actual code and documentation.

For each capability record current revision, file/symbol evidence, working/partial/missing/conflicting/unverified status, dependencies, proposed change and test. A definition or UI control alone is not proof of runtime functionality. Preserve unsupported data during migration and avoid rigid registry/schema decisions before reconciliation.

## 16. Acceptance scenarios

Connected single-player scenario: select a character → spawn through level entry → walk/jump/attack → damage enemy → receive configured reward/progression → pick up/use item → transition level → checkpoint/respawn → save/reopen → swap controlled actor. Verify missing-state fallback, no duplicate rewards, no stale references and correct movement authority. Include a non-character actor.

Focused checks:

- Break a lightbulb: die completes to dead, emission stops, instance remains, persistent state restores correctly.
- Push a boulder: physical displacement works without intentional movement capability or competing transform owners.
- Spawn Pear/Apple/Explosive: same-name unrelated variables remain separate; shared and individual overrides resolve visibly; invalid override is rejected/reported.
- Change a class default: descendants inherit unless locally overridden; reset restores inheritance; runtime modifier does not rewrite definition.
- Rebind logical Action and remove Jump: actor-specific command mapping and capability gates remain correct.
- Approach a fishing spot: prompt advertises context; activation remaps inputs; termination restores previous mapping.
- Request missing water animation: related visual fallback is reported without granting swimming capability.
- Synchronize weapon/armor and grapple frames: attachment transforms and frame selection remain consistent.
- Restore checkpoint after reward/treasure: no duplicate grants or stale actor/audio/event references.
- Register a script function: compatible editor command and debug browser expose accurate typed parameters and descriptions.
- Edit a referenced record from a context menu: original and local override remain distinct; shared draft and undo behave consistently.

## 17. Wiki publication and maintenance

Each numbered section can become a standalone Wiki page. Preserve the distinction between confirmed design direction, reference examples, recommendations and verified implementation. Link pages by shared terminology instead of duplicating contracts. Update implementation status only after source inspection and tests. Suggested index: Actor Standard; Composition and Data; Gameplay Execution; Input and Control; Movement and Collision; Animation and Presentation; Relationships and Perception; Spawners and Persistence; Editor Design; Debugging; Implementation and Acceptance.

Source basis: Actor-Standards-Research-Brief.md (Atlas and Mech research input, compiled by President) and subsequent PowerSurge design workshops through 20 December 2026. This handout supersedes earlier conflicting conceptual proposals, but does not certify current code behavior. No repository changes or Wiki publication are included. Exact API spellings, serialization, module conflict resolution, fallback dictionary, timing policies and detailed UI layouts remain subject to technical reconciliation.

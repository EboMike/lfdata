from __future__ import annotations

from datetime import datetime, timezone
import pytest
from lfdata.model import (
    GameEntity,
    GameEvent,
    GameTeam,
    LFGame,
    LFRole,
    PlayerStateHistory,
)
from lfdata.model.gametypes.laserball_events import (
    LASERBALL_EVENT_BLOCK,
    LASERBALL_EVENT_CLEAR,
    LASERBALL_EVENT_GETS_BALL,
    LASERBALL_EVENT_GOAL,
    LASERBALL_EVENT_PASS,
    LASERBALL_EVENT_ROUND_END,
    LASERBALL_EVENT_ROUND_START,
    LASERBALL_EVENT_STEAL,
)
from lfdata.model.gametypes.sm5_events import (
    SM5_EVENT_ACTIVATE_NUKE,
    SM5_EVENT_ACTIVATE_RAPID_FIRE,
    SM5_EVENT_BASE_AWARDED,
    SM5_EVENT_DAMAGED_OPPONENT,
    SM5_EVENT_DESTROY_BASE,
    SM5_EVENT_DETONATE_NUKE,
    SM5_EVENT_DOWNED_OPPONENT,
    SM5_EVENT_HIT_BASE,
    SM5_EVENT_LOCKING,
    SM5_EVENT_MISS,
    SM5_EVENT_MISSILE_BASE_DAMAGE,
    SM5_EVENT_MISSILE_BASE_DESTROY,
    SM5_EVENT_MISSILE_DOWN_OPPONENT,
    SM5_EVENT_MISSILE_MISS,
    SM5_EVENT_MISSION_START,
    SM5_EVENT_PENALTY,
    SM5_EVENT_RESUPPLY_AMMO,
    SM5_EVENT_RESUPPLY_LIVES,
)
from lfdata.video.generator import (
    VisualElementGenerator,
    LFNukeInterval,
    LFTeamTransition,
)
from lfdata.video.element import (
    LFEventLogEntry,
    LFPlayerEventLogEntry,
)


def test_visual_element_generator() -> None:
    # 1. Create mock game
    game = LFGame(
        game_id='test_vid_game', timestamp=datetime.now(), game_type='SM5'
    )

    # Teams
    t1 = GameTeam(
        game_id='test_vid_game',
        team_index=0,
        desc='Fire Team',
        color_enum=11,
        color_desc='Fire',
        color_rgb='#FF5000',
    )
    game.teams = [t1]

    # Entity (Commander on team 0)
    cmd = GameEntity(
        game_id='test_vid_game',
        entity_id='C1',
        type='player',
        desc='Sqnfdcp',
        team_index=0,
        level=1,
        category=1,
        battlesuit='Maverick',
    )
    game.entities = [cmd]

    # E2 downs C1 at 3000 ms
    e2 = GameEntity(
        game_id='test_vid_game',
        entity_id='E2',
        type='player',
        desc='Enemy',
        team_index=1,
        level=1,
        category=3,
        battlesuit='Interceptor',
    )
    game.entities.append(e2)

    events = [
        GameEvent(
            game_id='test_rule_game',
            time=0,
            event_type=SM5_EVENT_MISSION_START,
            action='start',
            raw_message='',
        ),
        GameEvent(
            game_id='test_rule_game',
            time=3000,
            event_type=SM5_EVENT_DOWNED_OPPONENT,
            actor_entity_id='E2',
            target_entity_id='C1',
            action='zaps',
            raw_message='',
        ),
    ]
    game.events = events

    hud_gen = VisualElementGenerator(game, 'Sqnfdcp')

    # 1. Generate at 1000 ms (active player)
    elements_active = hud_gen.generate_at(1000)

    types = [el.element_type for el in elements_active]
    assert 'text' in types

    texts = [el.text for el in elements_active if el.text]
    assert 'Game Type: SM5' in texts
    assert 'Sqnfdcp' in texts
    assert 'Commander' in texts
    assert '0' in texts

    counters = {
        el.icon: el for el in elements_active if el.element_type == 'counter'
    }
    assert 'lives' in counters
    assert counters['lives'].current_value == 15
    assert counters['lives'].max_value == 30
    assert 'shots' in counters
    assert counters['shots'].current_value == 30
    assert counters['shots'].max_value == 60
    assert 'missiles' in counters
    assert counters['missiles'].current_value == 5
    assert counters['missiles'].max_value == 5
    assert 'sp' in counters
    assert counters['sp'].current_value == 0
    assert counters['sp'].max_value == 99

    assert not any(el.element_type == 'downtime_bar' for el in elements_active)

    # 2. Generate at 5000 ms (downed player, safe phase)
    elements_down = hud_gen.generate_at(5000)

    bar_el = next(
        (el for el in elements_down if el.element_type == 'downtime_bar'), None
    )
    assert bar_el is not None
    assert bar_el.safe_ms == 2000
    assert bar_el.resettable_ms == 4000


def test_visual_element_generator_authoritative_downtime_bar() -> None:
    game = LFGame(
        game_id='test_auth_dt_game',
        timestamp=datetime.now(),
        game_type='SM5',
        duration=15000,
    )
    t1 = GameTeam(
        game_id='test_auth_dt_game',
        team_index=0,
        desc='Fire Team',
        color_enum=11,
        color_desc='Fire',
        color_rgb='#FF5000',
    )
    game.teams = [t1]
    cmd = GameEntity(
        game_id='test_auth_dt_game',
        entity_id='C1',
        type='player',
        desc='Sqnfdcp',
        team_index=0,
        level=1,
        category=1,
        battlesuit='Maverick',
    )
    game.entities = [cmd]
    game.events = [
        GameEvent(
            game_id='test_auth_dt_game',
            time=0,
            event_type=SM5_EVENT_MISSION_START,
            action='start',
            raw_message='',
        ),
    ]
    game.state_history = [
        PlayerStateHistory(
            game_id='test_auth_dt_game', time=0, entity_id='C1', state=0
        ),
        PlayerStateHistory(
            game_id='test_auth_dt_game', time=2000, entity_id='C1', state=3
        ),
        PlayerStateHistory(
            game_id='test_auth_dt_game', time=6000, entity_id='C1', state=2
        ),
        PlayerStateHistory(
            game_id='test_auth_dt_game', time=10000, entity_id='C1', state=0
        ),
    ]

    hud_gen = VisualElementGenerator(game, 'Sqnfdcp')

    # At 1000 ms: player is active, no downtime bar
    elements_active = hud_gen.generate_at(1000)
    assert not any(el.element_type == 'downtime_bar' for el in elements_active)

    # At 3000 ms: player is in state 3 (safe phase, 3000ms until resettable at 6000ms)
    elements_down = hud_gen.generate_at(3000)
    bar_el = next(
        (el for el in elements_down if el.element_type == 'downtime_bar'), None
    )
    assert bar_el is not None
    assert bar_el.safe_ms == 3000
    assert bar_el.resettable_ms == 4000

    # At 7000 ms: player is in state 2 (resettable phase, safe_ms=0, 3000ms left until 10000ms)
    elements_resettable = hud_gen.generate_at(7000)
    bar_res = next(
        (el for el in elements_resettable if el.element_type == 'downtime_bar'),
        None,
    )
    assert bar_res is not None
    assert bar_res.safe_ms == 0
    assert bar_res.resettable_ms == 3000

    # At 11000 ms: player is back up, no downtime bar
    elements_up = hud_gen.generate_at(11000)
    assert not any(el.element_type == 'downtime_bar' for el in elements_up)


def test_visual_element_generator_new_features() -> None:
    game = LFGame(
        game_id='test_vid_game2',
        timestamp=datetime.now(),
        game_type='SM5',
        duration=4000,
    )
    t1 = GameTeam(
        game_id='test_vid_game2',
        team_index=0,
        desc='Fire Team',
        color_enum=11,
        color_desc='Fire',
        color_rgb='#FF5000',
    )
    game.teams = [t1]
    cmd = GameEntity(
        game_id='test_vid_game2',
        entity_id='C1',
        type='player',
        desc='Player1',
        team_index=0,
        level=1,
        category=1,
        battlesuit='Maverick',
    )
    game.entities = [cmd]
    game.events = [
        GameEvent(
            game_id='test_vid_game2',
            time=0,
            event_type=SM5_EVENT_MISSION_START,
            action='start',
            raw_message='',
        )
    ]

    hud_gen = VisualElementGenerator(game, 'Player1')

    elements = hud_gen.generate_at(1000)
    texts = [el.text for el in elements if el.text]
    assert '00:03' in texts

    elements_capped = hud_gen.generate_at(5000)
    texts_capped = [el.text for el in elements_capped if el.text]
    assert '00:00' in texts_capped

    sb_el = next(
        (el for el in elements if el.element_type == 'scoreboard'), None
    )
    assert sb_el is not None
    assert sb_el.scoreboard_data is not None
    teams = sb_el.scoreboard_data.teams
    assert len(teams) == 1
    team_data = teams[0]
    assert team_data.team_name == 'Fire Team'
    assert team_data.color_rgb == '#FF5000'
    assert len(team_data.players) == 1
    p_data = team_data.players[0]
    assert p_data.codename == 'Player1'
    assert p_data.role_name == 'Commander'
    assert p_data.score == 0
    assert p_data.lives == 15
    assert p_data.shots == 30
    assert p_data.missiles == 5
    assert p_data.special_points == 0
    assert team_data.totals.score == 0


def test_generator_heavy_no_special_points() -> None:
    game = LFGame(
        game_id='test_heavy_sp_generator',
        timestamp=datetime.now(),
        game_type='SM5',
    )
    t1 = GameTeam(
        game_id='test_heavy_sp_generator',
        team_index=0,
        desc='Fire Team',
        color_enum=11,
        color_desc='Fire',
        color_rgb='#FF5000',
    )
    game.teams = [t1]
    heavy = GameEntity(
        game_id='test_heavy_sp_generator',
        entity_id='H1',
        type='player',
        desc='HeavyPlayer',
        team_index=0,
        level=1,
        category=2,  # Heavy
        battlesuit='Titan',
    )
    game.entities = [heavy]
    game.events = [
        GameEvent(
            game_id='test_heavy_sp_generator',
            time=0,
            event_type=SM5_EVENT_MISSION_START,
            action='start',
            raw_message='',
        )
    ]

    hud_gen = VisualElementGenerator(game, 'HeavyPlayer')
    elements = hud_gen.generate_at(1000)

    counters = {el.icon: el for el in elements if el.element_type == 'counter'}
    assert 'sp' not in counters


def test_config_merging() -> None:

    from lfdata.video.generator import _merge_configs, DEFAULT_CONFIG

    custom = {
        'fps': 30,
        'elements': {'game_type': {'enabled': False, 'style': {'size': 12}}},
    }
    merged = _merge_configs(DEFAULT_CONFIG, custom)
    assert merged['fps'] == 30
    assert merged['elements']['game_type']['enabled'] is False
    assert merged['elements']['game_type']['style']['size'] == 12
    # Ensure other elements are preserved
    assert merged['elements']['time']['enabled'] is True


def test_animation_progress_and_fade_alpha() -> None:
    from lfdata.video.generator import apply_animation, get_fade_alpha

    # Linear
    assert apply_animation(0.5, 'linear') == 0.5
    # Ease-in
    assert apply_animation(0.5, 'ease-in') == 0.25
    # Ease-out
    assert apply_animation(0.5, 'ease-out') == 0.75
    # Ease-in-out
    assert apply_animation(0.5, 'ease-in-out') == 0.5
    assert apply_animation(0.25, 'ease-in-out') == 0.15625

    # Fade Alpha
    # linear: 1.0 - 0.5 = 0.5
    assert get_fade_alpha(500, 1000, 'linear') == 0.5
    # ease-in-out: 1.0 - 0.5 = 0.5
    assert get_fade_alpha(500, 1000, 'ease-in-out') == 0.5


def test_scoreboard_visual_rank_transition() -> None:
    from lfdata.video.generator import get_visual_rank

    trans = [
        LFTeamTransition(event_time_ms=1000, visual_rank=1.0, ranking=2),
        LFTeamTransition(event_time_ms=3000, visual_rank=2.0, ranking=1),
    ]
    # Before any transition
    assert get_visual_rank(0, 500, trans, 1, 'linear') == 1.0
    # During transition 1 (1000 -> 2000 ms)
    # At 1500 ms (linear progress = 0.5)
    assert get_visual_rank(0, 1500, trans, 1, 'linear') == 1.5
    # After transition 1 (2000 -> 3000 ms)
    assert get_visual_rank(0, 2500, trans, 1, 'linear') == 2.0
    # During transition 2 (3000 -> 4000 ms)
    # At 3250 ms (linear progress = 0.25)
    assert get_visual_rank(0, 3250, trans, 1, 'linear') == 1.75
    # After all transitions
    assert get_visual_rank(0, 5000, trans, 1, 'linear') == 1.0


def test_scoreboard_hp_total_filtering() -> None:
    from lfdata.model import GameTeam, GameEntity, GameEvent
    from lfdata.video.generator import VisualElementGenerator

    game = LFGame(
        game_id='test_hp_filter',
        timestamp=datetime.now(),
        game_type='SM5',
        duration=2000,
    )
    t1 = GameTeam(
        game_id='test_hp_filter',
        team_index=0,
        desc='Fire Team',
        color_enum=11,
        color_desc='Fire',
        color_rgb='#FF5000',
    )
    game.teams = [t1]

    # Commander (max_hp = 3)
    p1 = GameEntity(
        game_id='test_hp_filter',
        entity_id='P1',
        type='player',
        desc='Cmdr',
        team_index=0,
        level=1,
        category=1,
        battlesuit='Maverick',
    )
    # Scout (max_hp = 1)
    p2 = GameEntity(
        game_id='test_hp_filter',
        entity_id='P2',
        type='player',
        desc='Sct',
        team_index=0,
        level=1,
        category=3,
        battlesuit='Interceptor',
    )
    game.entities = [p1, p2]
    game.events = [
        GameEvent(
            game_id='test_hp_filter',
            time=0,
            event_type=SM5_EVENT_MISSION_START,
            action='start',
            raw_message='',
        )
    ]

    hud_gen = VisualElementGenerator(game, 'Cmdr')
    elements = hud_gen.generate_at(1000)
    sb_el = next(
        (el for el in elements if el.element_type == 'scoreboard'), None
    )
    assert sb_el is not None
    teams = sb_el.scoreboard_data.teams
    team_data = teams[0]

    # Assert player HP details in data dictionary
    p1_data = next(d for d in team_data.players if d.codename == 'Cmdr')
    p2_data = next(d for d in team_data.players if d.codename == 'Sct')
    assert p1_data.hp == 3
    assert p2_data.hp == 1
    assert p1_data.penalties == 0
    assert p2_data.penalties == 0

    # Total HP should only sum Commander (3), not Scout (1), so total is 3
    assert team_data.totals.hp == 3


def test_event_scroller_miss_filtering() -> None:
    from lfdata.model import GameTeam, GameEntity, GameEvent
    from lfdata.video.generator import VisualElementGenerator

    game = LFGame(
        game_id='test_scroller_miss',
        timestamp=datetime.now(),
        game_type='SM5',
        duration=5000,
    )
    t1 = GameTeam(
        game_id='test_scroller_miss',
        team_index=0,
        desc='Fire Team',
        color_enum=11,
        color_desc='Fire',
        color_rgb='#FF5000',
    )
    game.teams = [t1]

    p1 = GameEntity(
        game_id='test_scroller_miss',
        entity_id='P1',
        type='player',
        desc='Player1',
        team_index=0,
        level=1,
        category=1,
        battlesuit='Maverick',
    )
    p2 = GameEntity(
        game_id='test_scroller_miss',
        entity_id='P2',
        type='player',
        desc='Player2',
        team_index=0,
        level=1,
        category=3,
        battlesuit='Interceptor',
    )
    game.entities = [p1, p2]

    # Miss event and Zap event
    game.events = [
        GameEvent(
            game_id='test_scroller_miss',
            time=0,
            event_type=SM5_EVENT_MISSION_START,
            action='start',
            raw_message='',
        ),
        GameEvent(
            game_id='test_scroller_miss',
            time=1000,
            event_type=SM5_EVENT_MISS,
            actor_entity_id='P1',
            action='miss',
            raw_message='',
        ),
        GameEvent(
            game_id='test_scroller_miss',
            time=2000,
            event_type=SM5_EVENT_HIT_BASE,
            actor_entity_id='P1',
            target_entity_id='P2',
            action='zap',
            raw_message='',
        ),
    ]

    hud_gen = VisualElementGenerator(game, 'Player1')
    elements = hud_gen.generate_at(3000)

    scroller_el = next(
        (el for el in elements if el.element_type == 'event_scroller'), None
    )
    assert scroller_el is not None
    events = scroller_el.events_data
    assert events is not None
    # Convert event descriptions to check
    descriptions = [ev.desc for ev in events]

    # Assert that start and zap events are logged, but miss event is not
    assert '* Mission Start *' in descriptions
    assert 'Player1 zaps Player2' in descriptions
    assert not any('misses' in desc for desc in descriptions)


def test_important_events_filtering() -> None:
    game = LFGame(
        game_id='test_important_filter',
        timestamp=datetime.now(),
        game_type='SM5',
        duration=10000,
    )
    t0 = GameTeam(
        game_id='test_important_filter',
        team_index=0,
        desc='Fire Team',
        color_enum=11,
        color_desc='Fire',
        color_rgb='#FF5000',
    )
    t1 = GameTeam(
        game_id='test_important_filter',
        team_index=1,
        desc='Earth Team',
        color_enum=12,
        color_desc='Earth',
        color_rgb='#00FF00',
    )
    game.teams = [t0, t1]

    # Medic player on Team 0
    medic = GameEntity(
        game_id='test_important_filter',
        entity_id='M0',
        type='player',
        desc='MedicPlayer',
        team_index=0,
        level=1,
        category=5,
        battlesuit='Maverick',
    )
    # Opponent player
    enemy = GameEntity(
        game_id='test_important_filter',
        entity_id='E1',
        type='player',
        desc='EnemyPlayer',
        team_index=1,
        level=1,
        category=3,
        battlesuit='Maverick',
    )
    game.entities = [medic, enemy]

    # Create a list of events to test:
    # 1. 0100 Mission Start (is_important = False)
    # 2. 0204 Base Destroy by Zap (is_important = False)
    # 3. 0303 Base Destroy by Missile (is_important = False)
    # 4. 0B03 Target Award (is_important = False)
    # 5. 0404 Nuke Activate (is_important = True)
    # 6. 0405 Nuke Detonate (is_important = True)
    events = [
        GameEvent(
            game_id='test_important_filter',
            time=0,
            event_type=SM5_EVENT_MISSION_START,
            action='start',
            raw_message='',
        ),
        # Base zap
        GameEvent(
            game_id='test_important_filter',
            time=1000,
            event_type=SM5_EVENT_DESTROY_BASE,
            actor_entity_id='E1',
            target_entity_id='B0',
            action='base_destroy',
            raw_message='',
        ),
        # Base missile
        GameEvent(
            game_id='test_important_filter',
            time=1500,
            event_type=SM5_EVENT_MISSILE_BASE_DESTROY,
            actor_entity_id='E1',
            target_entity_id='B0',
            action='base_destroy_missile',
            raw_message='',
        ),
        # Target award
        GameEvent(
            game_id='test_important_filter',
            time=1800,
            event_type=SM5_EVENT_BASE_AWARDED,
            actor_entity_id='E1',
            target_entity_id='B0',
            action='target_award',
            raw_message='',
        ),
        # Nuke activate
        GameEvent(
            game_id='test_important_filter',
            time=2000,
            event_type=SM5_EVENT_ACTIVATE_NUKE,
            actor_entity_id='E1',
            action='nuke_activate',
            raw_message='',
        ),
        # Nuke detonate
        GameEvent(
            game_id='test_important_filter',
            time=3000,
            event_type=SM5_EVENT_DETONATE_NUKE,
            actor_entity_id='E1',
            action='nuke_detonate',
            raw_message='',
        ),
    ]

    # Spaced zaps:
    # 17 zaps are needed to reduce lives from 17 to 0.
    # Spacing of 9000 ms starting from 12000 ms.
    for i in range(17):
        events.append(
            GameEvent(
                game_id='test_important_filter',
                time=12000 + i * 9000,
                event_type=SM5_EVENT_DOWNED_OPPONENT,
                actor_entity_id='E1',
                target_entity_id='M0',
                action='zap',
                raw_message='',
            )
        )

    game.events = events

    hud_gen = VisualElementGenerator(game, 'MedicPlayer')
    # Generate at 180000 ms so all events are processed
    hud_gen.generate_at(180000)

    # Assert importance based on time
    time_to_importance = {ev.time: ev.is_important for ev in hud_gen.event_log}

    # Verify that:
    # time 0 (Mission Start) -> False
    assert time_to_importance[0] is False
    # time 1000 (Base destroy by zap) -> False
    assert time_to_importance[1000] is False
    # time 1500 (Base destroy by missile) -> False
    assert time_to_importance[1500] is False
    # time 1800 (Target award) -> False
    assert time_to_importance[1800] is False
    # time 2000 (Nuke activate) -> True
    assert time_to_importance[2000] is True
    # time 3000 (Nuke detonate) -> True
    assert time_to_importance[3000] is True

    # Check for medic lives checkpoint event (divisible by 5) at 21000 ms
    assert time_to_importance[21000] is True
    medic_events = [ev for ev in hud_gen.event_log if ev.time == 21000]
    medic_event = next(
        (ev for ev in medic_events if ev.desc.startswith('Medic')), None
    )
    assert medic_event is not None
    assert medic_event.desc == 'Medic MedicPlayer has 15 lives left'
    assert medic_event.is_important is True

    # Check for player elimination event at 156000 ms
    assert time_to_importance[156000] is True

    # Check that Team Elimination (which happens at 156000 ms) is NOT important
    events_at_156000 = [ev for ev in hud_gen.event_log if ev.time == 156000]
    team_elim_event = next(
        (
            ev
            for ev in events_at_156000
            if 'Team Fire Team Eliminated' in ev.desc
        ),
        None,
    )
    assert team_elim_event is not None
    assert team_elim_event.is_important is False


def test_generator_commander_nuke_events() -> None:
    game = LFGame(
        game_id='test_cmdr_nukes',
        timestamp=datetime.now(),
        game_type='SM5',
        duration=120000,
    )
    t0 = GameTeam(
        game_id='test_cmdr_nukes',
        team_index=0,
        desc='Fire Team',
        color_enum=11,
        color_rgb='#FF5000',
    )
    t1 = GameTeam(
        game_id='test_cmdr_nukes',
        team_index=1,
        desc='Earth Team',
        color_enum=12,
        color_rgb='#00FF00',
    )
    game.teams = [t0, t1]

    cmdr = GameEntity(
        game_id='test_cmdr_nukes',
        entity_id='C0',
        type='player',
        desc='CommanderPlayer',
        team_index=0,
        level=1,
        category=1,
        battlesuit='Battlesuit 1',
    )
    enemy = GameEntity(
        game_id='test_cmdr_nukes',
        entity_id='E1',
        type='player',
        desc='EnemyPlayer',
        team_index=1,
        level=1,
        category=2,
        battlesuit='Battlesuit 2',
    )
    game.entities = [cmdr, enemy]

    events = [
        GameEvent(
            game_id='test_cmdr_nukes',
            time=0,
            event_type=SM5_EVENT_MISSION_START,
            action='start',
            raw_message='',
        )
    ]

    for i in range(1, 41):
        events.append(
            GameEvent(
                game_id='test_cmdr_nukes',
                time=i * 1000,
                event_type=SM5_EVENT_DAMAGED_OPPONENT,
                actor_entity_id='C0',
                target_entity_id='E1',
                action='zap',
                raw_message='',
            )
        )

    # Commander activates nuke at 45000 ms (0404)
    events.append(
        GameEvent(
            game_id='test_cmdr_nukes',
            time=45000,
            event_type=SM5_EVENT_ACTIVATE_NUKE,
            actor_entity_id='C0',
            action='nuke_activate',
            raw_message='',
        )
    )

    # Commander gains 20 more points (reaches 40 again) at 65000 ms
    for i in range(1, 21):
        events.append(
            GameEvent(
                game_id='test_cmdr_nukes',
                time=45000 + i * 1000,
                event_type=SM5_EVENT_DAMAGED_OPPONENT,
                actor_entity_id='C0',
                target_entity_id='E1',
                action='zap',
                raw_message='',
            )
        )

    game.events = events

    hud_gen = VisualElementGenerator(game, 'CommanderPlayer')
    hud_gen.generate_at(70000)

    nuke_events = [ev for ev in hud_gen.event_log if 'nuke' in ev.desc.lower()]

    # Event at 20000 ms: reaches 20 SP (1 nuke)
    ev_20k = next((ev for ev in nuke_events if ev.time == 20000), None)
    assert ev_20k is not None
    assert ev_20k.desc == 'CommanderPlayer has a nuke'
    assert ev_20k.is_important is True

    # No new nuke event at 21000 ms
    assert not any(ev.time == 21000 and 'has' in ev.desc for ev in nuke_events)

    # Event at 40000 ms: reaches 40 SP (2 nukes)
    ev_40k = next((ev for ev in nuke_events if ev.time == 40000), None)
    assert ev_40k is not None
    assert ev_40k.desc == 'CommanderPlayer has 2 nukes'
    assert ev_40k.is_important is True

    # At 45000 ms: nuke activated (no "has" nuke event)
    assert not any(ev.time == 45000 and 'has' in ev.desc for ev in nuke_events)

    # At 65000 ms: reaches 40 SP again (2 nukes)
    ev_65k = next((ev for ev in nuke_events if ev.time == 65000), None)
    assert ev_65k is not None
    assert ev_65k.desc == 'CommanderPlayer has 2 nukes'
    assert ev_65k.is_important is True


def test_generator_commander_nuke_events_earth_team() -> None:
    game = LFGame(
        game_id='test_cmdr_earth',
        timestamp=datetime.now(),
        game_type='SM5',
        duration=120000,
    )
    t0 = GameTeam(
        game_id='test_cmdr_earth',
        team_index=0,
        desc='Fire Team',
        color_enum=11,
        color_rgb='#FF5000',
    )
    t1 = GameTeam(
        game_id='test_cmdr_earth',
        team_index=1,
        desc='Earth Team',
        color_enum=12,
        color_rgb='#00FF00',
    )
    game.teams = [t0, t1]

    enemy = GameEntity(
        game_id='test_cmdr_earth',
        entity_id='F0',
        type='player',
        desc='FirePlayer',
        team_index=0,
        level=1,
        category=2,
        battlesuit='Battlesuit 1',
    )
    cmdr = GameEntity(
        game_id='test_cmdr_earth',
        entity_id='C1',
        type='player',
        desc='EarthCmdr',
        team_index=1,
        level=1,
        category=1,
        battlesuit='Battlesuit 2',
    )
    game.entities = [enemy, cmdr]

    events = [
        GameEvent(
            game_id='test_cmdr_earth',
            time=0,
            event_type=SM5_EVENT_MISSION_START,
            action='start',
            raw_message='',
        )
    ]
    # 60 zaps = 60 special points = 3 nukes
    for i in range(1, 61):
        events.append(
            GameEvent(
                game_id='test_cmdr_earth',
                time=i * 1000,
                event_type=SM5_EVENT_DAMAGED_OPPONENT,
                actor_entity_id='C1',
                target_entity_id='F0',
                action='zap',
                raw_message='',
            )
        )

    game.events = events
    hud_gen = VisualElementGenerator(game, 'EarthCmdr')
    hud_gen.generate_at(65000)

    ev_60k = next(
        (
            ev
            for ev in hud_gen.event_log
            if ev.time == 60000 and 'has' in ev.desc
        ),
        None,
    )
    assert ev_60k is not None
    assert ev_60k.desc == 'EarthCmdr has 3 nukes'
    assert ev_60k.is_important is True


def test_camera_shake_triggering() -> None:
    game = LFGame(
        game_id='test_shake_game',
        timestamp=datetime.now(),
        game_type='SM5',
        duration=10000,
    )
    t0 = GameTeam(
        game_id='test_shake_game',
        team_index=0,
        desc='Fire Team',
        color_enum=11,
        color_rgb='#FF5000',
    )
    t1 = GameTeam(
        game_id='test_shake_game',
        team_index=1,
        desc='Earth Team',
        color_enum=12,
        color_desc='Earth',
        color_rgb='#00FF00',
    )
    game.teams = [t0, t1]

    medic = GameEntity(
        game_id='test_shake_game',
        entity_id='M0',
        type='player',
        desc='MedicPlayer',
        team_index=0,
        level=1,
        category=5,
        battlesuit='Maverick',
    )
    enemy_cmd = GameEntity(
        game_id='test_shake_game',
        entity_id='E1',
        type='player',
        desc='EnemyCommander',
        team_index=1,
        level=1,
        category=1,
        battlesuit='Maverick',
    )
    game.entities = [medic, enemy_cmd]

    game.events = [
        GameEvent(
            game_id='test_shake_game',
            time=1000,
            event_type=SM5_EVENT_MISSILE_DOWN_OPPONENT,
            actor_entity_id='E1',
            target_entity_id='M0',
            action='missile',
            raw_message='',
        ),
        GameEvent(
            game_id='test_shake_game',
            time=3000,
            event_type=SM5_EVENT_DETONATE_NUKE,
            actor_entity_id='E1',
            action='nuke_detonate',
            raw_message='',
        ),
    ]

    hud_gen = VisualElementGenerator(game, 'MedicPlayer')

    # Verify camera shakes were precomputed
    assert len(hud_gen.camera_shakes) == 2

    shake1 = hud_gen.camera_shakes[0]
    assert shake1.start_ms == 1000
    assert shake1.duration_ms == 500
    assert shake1.strength == 0.01

    shake2 = hud_gen.camera_shakes[1]
    assert shake2.start_ms == 3000
    assert shake2.duration_ms == 1000
    assert shake2.strength == 0.03

    # Generate at 1250 ms (middle of shake 1: strength should be 0.005)
    elements = hud_gen.generate_at(1250)

    # Let's find game_type and player_name elements
    el_gt = next(
        (
            el
            for el in elements
            if el.element_type == 'text' and el.text and 'Game Type' in el.text
        ),
        None,
    )
    el_pn = next(
        (
            el
            for el in elements
            if el.element_type == 'text' and el.text == 'MedicPlayer'
        ),
        None,
    )
    assert el_gt is not None
    assert el_pn is not None

    # Default positions:
    # game_type: x=0.98, y=0.96
    # player_name: x=0.5, y=0.05
    dx_gt = el_gt.x - 0.98
    dy_gt = el_gt.y - 0.96

    dx_pn = el_pn.x - 0.5
    dy_pn = el_pn.y - 0.05

    # Shakes should apply identical offsets
    assert abs(dx_gt - dx_pn) < 1e-7
    assert abs(dy_gt - dy_pn) < 1e-7

    # Offsets should be within the strength bound of 0.005 (at 1250 ms)
    assert abs(dx_gt) <= 0.005 + 1e-7
    assert abs(dy_gt) <= 0.005 + 1e-7

    # Verify that at 1600 ms (after shake 1 ends), the offset is exactly 0
    elements_idle = hud_gen.generate_at(1600)
    el_gt_idle = next(
        (
            el
            for el in elements_idle
            if el.element_type == 'text' and el.text and 'Game Type' in el.text
        ),
        None,
    )
    assert el_gt_idle is not None
    assert abs(el_gt_idle.x - 0.98) < 1e-7
    assert abs(el_gt_idle.y - 0.96) < 1e-7


def test_multiline_text_slot_allocation() -> None:
    from lfdata.model import LFGame
    from lfdata.video import VisualElementGenerator

    # 1. Create a game with team and entities
    game = LFGame(
        game_id='test_multiline_game',
        timestamp=datetime.now(),
        game_type='SM5',
        duration=15000,
    )
    hud_gen = VisualElementGenerator(game, 'Player1')

    # Directly populate player_event_log to test simulation behavior
    hud_gen.player_event_log = [
        LFPlayerEventLogEntry(time=1000, desc='event 1'),  # Expires at 4000
        LFPlayerEventLogEntry(time=3000, desc='event 2'),  # Expires at 6000
        LFPlayerEventLogEntry(time=5000, desc='event 3'),  # Expires at 8000
        LFPlayerEventLogEntry(time=7000, desc='event 4'),  # Expires at 10000
    ]

    # Test slot allocation logic at different times:
    # At t=2000: event 1 should be in Slot 0, others None
    slots_2000 = hud_gen._get_active_multiline_lines(
        event_list=hud_gen.player_event_log,
        time_ms=2000,
        fade_time_ms=3000,
    )
    assert slots_2000[0] is not None and slots_2000[0].text == 'event 1'
    assert slots_2000[1] is None
    assert slots_2000[2] is None

    # At t=3500: event 1 is active in Slot 0, event 2 in Slot 1
    slots_3500 = hud_gen._get_active_multiline_lines(
        event_list=hud_gen.player_event_log,
        time_ms=3500,
        fade_time_ms=3000,
    )
    assert slots_3500[0] is not None and slots_3500[0].text == 'event 1'
    assert slots_3500[1] is not None and slots_3500[1].text == 'event 2'
    assert slots_3500[2] is None

    # At t=5500: event 2 active in Slot 1, event 3 goes to Slot 0
    slots_5500 = hud_gen._get_active_multiline_lines(
        event_list=hud_gen.player_event_log,
        time_ms=5500,
        fade_time_ms=3000,
    )
    assert slots_5500[0] is not None and slots_5500[0].text == 'event 3'
    assert slots_5500[1] is not None and slots_5500[1].text == 'event 2'
    assert slots_5500[2] is None

    # At t=7500: event 3 in Slot 0, event 4 goes to Slot 1
    slots_7500 = hud_gen._get_active_multiline_lines(
        event_list=hud_gen.player_event_log,
        time_ms=7500,
        fade_time_ms=3000,
    )
    assert slots_7500[0] is not None and slots_7500[0].text == 'event 3'
    assert slots_7500[1] is not None and slots_7500[1].text == 'event 4'
    assert slots_7500[2] is None

    # 2. Test nuke dynamic durations
    # Nuke activates at 2000, cancels/detonates at 8000
    hud_gen.nuke_intervals = [
        LFNukeInterval(start_ms=2000, end_ms=8000, nuker_name='CommanderA'),
    ]
    hud_gen.event_log = [
        LFEventLogEntry(
            time=2000,
            desc='CommanderA activates nuke',
            is_important=True,
        ),
        LFEventLogEntry(
            time=8000,
            desc='CommanderA detonates nuke',
            is_important=True,
        ),
    ]

    # At t=5000: 'activates nuke' should be in Slot 0, duration is 6000 ms
    slots_5000 = hud_gen._get_active_multiline_lines(
        event_list=hud_gen.event_log,
        time_ms=5000,
        fade_time_ms=5000,
        is_game_events=True,
    )
    assert slots_5000[0] is not None
    assert 'activates nuke' in slots_5000[0].text
    assert slots_5000[0].duration == 6000
    assert slots_5000[0].is_nuke_act is True

    # At t=9000: 'activates nuke' expired, 'detonates nuke' active in Slot 0
    slots_9000 = hud_gen._get_active_multiline_lines(
        event_list=hud_gen.event_log,
        time_ms=9000,
        fade_time_ms=5000,
        is_game_events=True,
    )
    assert slots_9000[0] is not None
    assert 'detonates nuke' in slots_9000[0].text
    assert slots_9000[0].duration == 5000
    assert slots_9000[0].is_nuke_act is False

    # 3. Test multi-line text vertical offsets on UIElement list
    game.teams = []
    game.entities = []
    hud_gen.entity_id = 'P1'
    hud_gen.player_event_log = [
        LFPlayerEventLogEntry(time=1000, desc='event 1'),
        LFPlayerEventLogEntry(time=2000, desc='event 2'),
    ]
    hud_gen._get_state_at = lambda t: ({}, {})

    elements = hud_gen.generate_at(2500)
    pe_elements = [
        el
        for el in elements
        if el.element_type == 'text' and el.text in ('event 1', 'event 2')
    ]
    assert len(pe_elements) == 2

    pe1 = next(el for el in pe_elements if el.text == 'event 1')
    pe2 = next(el for el in pe_elements if el.text == 'event 2')

    # default player_events y = 0.18, font size = 18.
    # line_height = (18 * 1.3) / 800 = 0.02925
    assert abs(pe1.y - 0.18) < 1e-7
    assert abs(pe2.y - 0.20925) < 1e-7


def test_player_events_evict_oldest_when_full() -> None:
    from lfdata.model import LFGame
    from lfdata.video import VisualElementGenerator

    game = LFGame(
        game_id='test_evict_oldest',
        timestamp=datetime.now(),
        game_type='SM5',
        duration=15000,
    )
    hud_gen = VisualElementGenerator(game=game, player_name=None)

    # 3-line capacity: slots fill with events at 1000, 1500, 2000.
    # When event 4 arrives at 2200, slot 0 (oldest, start=1000) is reused.
    # When event 5 arrives at 2400, slot 1 (oldest, start=1500) is reused.
    events = [
        LFPlayerEventLogEntry(time=1000, desc='event 1'),
        LFPlayerEventLogEntry(time=1500, desc='event 2'),
        LFPlayerEventLogEntry(time=2000, desc='event 3'),
        LFPlayerEventLogEntry(time=2200, desc='event 4'),
        LFPlayerEventLogEntry(time=2400, desc='event 5'),
    ]

    slots_2300 = hud_gen._get_active_multiline_lines(
        event_list=events,
        time_ms=2300,
        fade_time_ms=5000,
        max_lines=3,
        is_game_events=False,
    )
    assert slots_2300[0] is not None and slots_2300[0].text == 'event 4'
    assert slots_2300[1] is not None and slots_2300[1].text == 'event 2'
    assert slots_2300[2] is not None and slots_2300[2].text == 'event 3'

    slots_2500 = hud_gen._get_active_multiline_lines(
        event_list=events,
        time_ms=2500,
        fade_time_ms=5000,
        max_lines=3,
        is_game_events=False,
    )
    assert slots_2500[0] is not None and slots_2500[0].text == 'event 4'
    assert slots_2500[1] is not None and slots_2500[1].text == 'event 5'
    assert slots_2500[2] is not None and slots_2500[2].text == 'event 3'


def test_indicator_interval_configuration() -> None:
    """Verifies parsing of indicator interval from config and default rules."""
    from datetime import datetime
    from lfdata.model import LFGame, LFRole
    from lfdata.video import VisualElementGenerator
    from lfdata.replay.state import LFReplayPlayerState

    game = LFGame(
        game_id='test_indicator_game',
        timestamp=datetime.now(),
        game_type='SM5',
    )
    # 1. Test helper parsing
    gen = VisualElementGenerator(game, 'Player1')
    assert gen._parse_indicator_interval(20) == 20
    assert gen._parse_indicator_interval('every 20') == 20
    assert gen._parse_indicator_interval('every 15') == 15
    assert gen._parse_indicator_interval('None') is None
    assert gen._parse_indicator_interval('none') is None
    assert gen._parse_indicator_interval(None) is None
    assert gen._parse_indicator_interval(0) is None
    assert gen._parse_indicator_interval(-5) is None

    # 2. Test default rules for role-based counters
    p_state = LFReplayPlayerState('P1', LFRole.COMMANDER, 0)
    elements = []
    gen._add_player_stats_hud_elements(elements, p_state)
    counters = {el.icon: el for el in elements if el.element_type == 'counter'}
    assert counters['missiles'].indicator_interval == 1
    assert counters['shields'].indicator_interval == 1
    assert counters['sp'].indicator_interval == 20

    # Medic
    p_medic = LFReplayPlayerState('P2', LFRole.MEDIC, 0)
    elements_med = []
    gen._add_player_stats_hud_elements(elements_med, p_medic)
    counters_med = {
        el.icon: el for el in elements_med if el.element_type == 'counter'
    }
    assert counters_med['sp'].indicator_interval == 10

    # Scout
    p_scout = LFReplayPlayerState('P3', LFRole.SCOUT, 0)
    elements_sct = []
    gen._add_player_stats_hud_elements(elements_sct, p_scout)
    counters_sct = {
        el.icon: el for el in elements_sct if el.element_type == 'counter'
    }
    assert counters_sct['sp'].indicator_interval == 15

    # 3. Test configuration overrides
    gen_override = VisualElementGenerator(
        game,
        'Player1',
        config={
            'elements': {
                'player_special_points': {'indicator_interval': 5},
                'player_missiles': {'indicator_interval': 'every 2'},
            }
        },
    )
    elements_over = []
    gen_override._add_player_stats_hud_elements(elements_over, p_state)
    counters_over = {
        el.icon: el for el in elements_over if el.element_type == 'counter'
    }
    assert counters_over['sp'].indicator_interval == 5
    assert counters_over['missiles'].indicator_interval == 2


def test_double_resupply_in_place_replacement() -> None:
    """Verifies that a double resupply replaces the previous resupply event."""
    from datetime import datetime
    from lfdata.model import LFGame, GameEvent
    from lfdata.video import VisualElementGenerator

    game = LFGame(
        game_id='test_double_resup_game',
        timestamp=datetime.now(),
        game_type='SM5',
    )
    gen = VisualElementGenerator(game, 'Player1')
    gen.entity_id = 'P1'
    gen.entity_names = {'P1': 'Player1', 'A1': 'AmmoX', 'M1': 'MedicY'}
    from unittest.mock import MagicMock

    mock_replay = MagicMock()
    mock_replay.game_state.players = {}
    mock_replay.game_state.teams = {}

    # Bypass snapshots early exit
    gen.snapshots = [(0, {}, {}), (0, {}, {})]

    # 1. Simulate single ammo resupply at 1000ms
    ev1 = GameEvent(
        game_id='test_double_resup_game',
        time=1000,
        event_type=SM5_EVENT_RESUPPLY_AMMO,
        actor_entity_id='A1',
        target_entity_id='P1',
    )
    gen._process_hud_event_triggers(ev1, mock_replay, '')

    assert len(gen.player_event_log) == 1
    assert gen.player_event_log[0].desc == 'Resupplied shots by AmmoX'
    assert gen.player_event_log[0].time == 1000

    # 2. Simulate medic resupply at 1500ms (within 1000ms, triggering double-resupply)
    ev2 = GameEvent(
        game_id='test_double_resup_game',
        time=1500,
        event_type=SM5_EVENT_RESUPPLY_LIVES,
        actor_entity_id='M1',
        target_entity_id='P1',
    )
    gen._process_hud_event_triggers(ev2, mock_replay, '')

    # Verifies that it replaced in-place and NO new event was appended
    assert len(gen.player_event_log) == 1
    event_entry = gen.player_event_log[0]
    assert event_entry.time == 1000
    assert event_entry.desc == 'Resupplied shots by AmmoX'
    assert (
        event_entry.double_resup_desc == 'Double-resupply by AmmoX and MedicY'
    )
    assert event_entry.double_resup_time == 1500

    # 3. Verify multiline slot allocation resolves correctly at different times
    # At t = 1200ms: should show original single resupply text
    slots_1200 = gen._get_active_multiline_lines(
        event_list=gen.player_event_log,
        time_ms=1200,
        fade_time_ms=3000,
    )
    assert slots_1200[0] is not None
    assert slots_1200[0].text == 'Resupplied shots by AmmoX'

    # At t = 1600ms: should show double resupply text
    slots_1600 = gen._get_active_multiline_lines(
        event_list=gen.player_event_log,
        time_ms=1600,
        fade_time_ms=3000,
    )
    assert slots_1600[0] is not None
    assert slots_1600[0].text == 'Double-resupply by AmmoX and MedicY'


def test_new_ui_elements_and_custom_fields() -> None:
    from datetime import datetime
    from lfdata.model import LFGame
    from lfdata.video.generator import VisualElementGenerator

    # 1. Create a game with a known timestamp
    dt = datetime(2024, 1, 14, 20, 57, 10)
    game = LFGame(
        game_id='test_ui_game',
        timestamp=dt,
        game_type='SM5',
        start='20240114205710',
        centre='4-43',
        arena_name='Invasion',
    )

    # 2. Test default settings (date_of_game enabled, user defined disabled)
    hud_gen = VisualElementGenerator(game, None)
    elements = hud_gen.generate_at(1000)

    # Ensure date_of_game is in elements, and formatted with default format
    date_el = next(
        (
            el
            for el in elements
            if el.element_type == 'text' and el.text and '1/14/24' in el.text
        ),
        None,
    )
    assert date_el is not None
    assert date_el.align == 'right'
    assert date_el.x == 0.98
    assert date_el.y == 0.92
    assert date_el.style.size == 18

    # Ensure user defined texts are not in elements by default
    user1_el = next(
        (el for el in elements if el.text == 'Custom Banner 1'), None
    )
    assert user1_el is None
    user2_el = next(
        (el for el in elements if el.text == 'Custom Banner 2'), None
    )
    assert user2_el is None
    centre_el = next((el for el in elements if el.text == 'Invasion'), None)
    assert centre_el is None

    # 3. Test config overrides: custom format for date, and enable user texts
    config = {
        'elements': {
            'date_of_game': {
                'format': '%Y/%m/%d',
            },
            'user_defined_text_1': {
                'enabled': True,
                'text': 'Custom Banner 1',
            },
            'user_defined_text_2': {
                'enabled': True,
                'text': 'Custom Banner 2',
            },
            'centre_name': {
                'enabled': True,
            },
        }
    }
    hud_gen_override = VisualElementGenerator(game, None, config=config)
    elements_over = hud_gen_override.generate_at(1000)

    # Check custom format date
    date_el_over = next(
        (
            el
            for el in elements_over
            if el.element_type == 'text' and el.text == '2024/01/14'
        ),
        None,
    )
    assert date_el_over is not None

    # Check user defined text 1
    user1_el_over = next(
        (
            el
            for el in elements_over
            if el.element_type == 'text' and el.text == 'Custom Banner 1'
        ),
        None,
    )
    assert user1_el_over is not None
    assert user1_el_over.align == 'left'
    assert user1_el_over.x == 0.1
    assert user1_el_over.y == 0.6
    assert user1_el_over.style.size == 20

    # Check user defined text 2
    user2_el_over = next(
        (
            el
            for el in elements_over
            if el.element_type == 'text' and el.text == 'Custom Banner 2'
        ),
        None,
    )
    assert user2_el_over is not None
    assert user2_el_over.align == 'left'
    assert user2_el_over.x == 0.1
    assert user2_el_over.y == 0.7
    assert user2_el_over.style.size == 20

    # Check centre name
    centre_el_over = next(
        (
            el
            for el in elements_over
            if el.element_type == 'text' and el.text == 'Invasion'
        ),
        None,
    )
    assert centre_el_over is not None
    assert centre_el_over.align == 'left'
    assert centre_el_over.x == 0.1
    assert centre_el_over.y == 0.8
    assert centre_el_over.style.size == 20


def test_player_name_normalization_matching() -> None:
    from datetime import datetime
    from lfdata.model import LFGame, GameEntity
    from lfdata.video import VisualElementGenerator

    game = LFGame(
        game_id='test_norm_game',
        timestamp=datetime.now(),
        game_type='SM5',
    )
    p = GameEntity(
        game_id='test_norm_game',
        entity_id='P123',
        type='player',
        desc=' anchovy!',
        team_index=0,
        level=1,
        category=1,
        battlesuit='Maverick',
    )
    game.entities = [p]

    gen1 = VisualElementGenerator(game, ' anchovy!')
    assert gen1.entity_id == 'P123'
    assert gen1.player_name == ' anchovy!'

    gen2 = VisualElementGenerator(game, 'anchovy')
    assert gen2.entity_id == 'P123'
    assert gen2.player_name == ' anchovy!'

    gen3 = VisualElementGenerator(game, ' &nbsp;anchovy!')
    assert gen3.entity_id == 'P123'
    assert gen3.player_name == ' anchovy!'

    gen4 = VisualElementGenerator(game, 'sardine')
    assert gen4.entity_id is None
    assert gen4.player_name == 'sardine'


def test_normalized_game_type_element() -> None:
    from datetime import datetime
    from lfdata.model import LFGame
    from lfdata.video.generator import VisualElementGenerator

    # 1. Default config: normalized_game_type is disabled
    game = LFGame(
        game_id='test_norm_ui',
        timestamp=datetime.now(),
        game_type='Space Marines 5 Tournament Edition',
    )
    gen_default = VisualElementGenerator(game, None)
    elements_default = gen_default.generate_at(1000)

    norm_el_default = next(
        (
            el
            for el in elements_default
            if el.element_type == 'text' and el.text == 'Game Type: SM5'
        ),
        None,
    )
    assert norm_el_default is None

    # 2. Custom config: enable normalized_game_type
    config = {'elements': {'normalized_game_type': {'enabled': True}}}
    gen_enabled = VisualElementGenerator(game, None, config=config)
    elements_enabled = gen_enabled.generate_at(1000)

    norm_el_enabled = next(
        (
            el
            for el in elements_enabled
            if el.element_type == 'text' and el.text == 'SM5'
        ),
        None,
    )
    assert norm_el_enabled is not None
    assert norm_el_enabled.align == 'right'
    assert norm_el_enabled.x == 0.98
    assert norm_el_enabled.y == 0.96
    assert norm_el_enabled.style.size == 14


def test_jinja_rendering_and_caching() -> None:
    from datetime import datetime
    from lfdata.model import LFGame, GameEntity
    from lfdata.video.generator import VisualElementGenerator

    # 1. Create a game and commander player entity to test player stats variables
    dt = datetime(2026, 6, 9, 20, 0, 0)
    game = LFGame(
        game_id='test_jinja_game',
        timestamp=dt,
        game_type='SM5',
        start='20260609200000',
        centre='4-43',
        arena_name='Invasion',
    )
    p = GameEntity(
        game_id='test_jinja_game',
        entity_id='P1',
        type='player',
        desc='CommanderA',
        team_index=0,
        level=1,
        category=1,  # Commander
        battlesuit='Maverick',
    )
    game.entities = [p]

    # Create dummy snapshot for player stats
    hud_gen = VisualElementGenerator(game, 'CommanderA')
    from unittest.mock import MagicMock

    mock_player_state = MagicMock()
    mock_player_state.entity_id = 'P1'
    mock_player_state.score = 500
    mock_player_state.lives = 15
    mock_player_state.shots = 30
    mock_player_state.missiles = 5
    mock_player_state.special_points = 20
    mock_player_state.hp = 3
    mock_player_state.max_hp = 3
    mock_player_state.role.display_name = 'Commander'
    mock_player_state.role.max_lives = 30
    mock_player_state.role.max_shots = 60
    mock_player_state.role.start_missiles = 5
    mock_player_state.is_down.return_value = False
    mock_player_state.is_eliminated.return_value = False

    # Mock _get_state_at to return our mocked state
    hud_gen._get_state_at = lambda t: ({'P1': mock_player_state}, {})

    # Generate at 1000ms
    elements = hud_gen.generate_at(1000)

    # 2. Check that variables blob is populated correctly
    # game_type should be f'Game Type: {self.game.game_type}'
    assert hud_gen.current_variables['game_type'] == 'Game Type: SM5'
    assert hud_gen.current_variables['centre_name'] == 'Invasion'
    assert hud_gen.current_variables['player_name'] == 'CommanderA'
    assert hud_gen.current_variables['player_role'] == 'Commander'
    assert hud_gen.current_variables['player_score'] == '500'
    assert hud_gen.current_variables['time'] == '00:00'

    # Check default template rendering: el_game_type should show 'Game Type: SM5'
    el_gt = next(
        el for el in elements if el.formatted_text == '{{ game_type }}'
    )
    assert el_gt.text == 'Game Type: SM5'

    # 3. Test custom formatted_text configuration
    config = {
        'elements': {
            'player_name': {
                'enabled': True,
                'formatted_text': 'Name: {{ player_name }} ({{ player_role }})',
            },
            'player_score': {
                'enabled': True,
                'formatted_text': 'PTS: {{ player_score }}',
            },
        }
    }
    hud_gen_custom = VisualElementGenerator(game, 'CommanderA', config=config)
    hud_gen_custom._get_state_at = lambda t: ({'P1': mock_player_state}, {})

    elements_custom = hud_gen_custom.generate_at(2000)
    el_name = next(
        el
        for el in elements_custom
        if el.formatted_text == 'Name: {{ player_name }} ({{ player_role }})'
    )
    assert el_name.text == 'Name: CommanderA (Commander)'

    el_score = next(
        el
        for el in elements_custom
        if el.formatted_text == 'PTS: {{ player_score }}'
    )
    assert el_score.text == 'PTS: 500'

    # 4. Verify caching behavior
    # Render same template and check that we hit the cache
    initial_cache_len = len(hud_gen_custom._jinja_cache)
    assert initial_cache_len > 0

    # Call _render_jinja_text directly and verify cache hit (cache size should not grow)
    res1 = hud_gen_custom._render_jinja_text(
        'PTS: {{ player_score }}',
        hud_gen_custom.current_variables,
    )
    assert res1 == 'PTS: 500'
    assert len(hud_gen_custom._jinja_cache) == initial_cache_len

    # 5. Test empty string formatted_text defaults to variable name
    config_empty = {
        'elements': {
            'player_score': {
                'enabled': True,
                'formatted_text': '',
            },
        }
    }
    hud_gen_empty = VisualElementGenerator(
        game, 'CommanderA', config=config_empty
    )
    hud_gen_empty._get_state_at = lambda t: ({'P1': mock_player_state}, {})

    elements_empty = hud_gen_empty.generate_at(2000)
    el_score_empty = next(
        el for el in elements_empty if el.formatted_text == '{{ player_score }}'
    )
    assert el_score_empty.text == '500'


def test_visible_end_ms_zero_stays_visible() -> None:
    """Tests that visible_end_ms set to 0 defaults to the end of the video."""
    from datetime import datetime
    from lfdata.model import LFGame
    from lfdata.video.generator import VisualElementGenerator

    game = LFGame(
        game_id='test_zero_end_game',
        timestamp=datetime.now(),
        game_type='SM5',
        duration=10000,
    )

    config = {
        'elements': {
            'player_name': {
                'enabled': True,
                'visible_end_ms': 0,
                'visible_start_ms': 1000,
            }
        }
    }

    hud_gen = VisualElementGenerator(game, None, config=config)

    el = hud_gen._create_ui_element(
        element_key='player_name',
    )

    assert el is not None
    assert el.visible_end_ms == 20000


def test_element_visible_at_video_end_ms() -> None:
    from datetime import datetime
    from lfdata.model import LFGame
    from lfdata.video.generator import VisualElementGenerator

    game = LFGame(
        game_id='test_end_vis_game',
        timestamp=datetime.now(),
        game_type='SM5',
        duration=10000,
    )
    config = {
        'pregame_delay_ms': 5000,
        'extra_footage_ms': 10000,
        'elements': {
            'game_type': {
                'enabled': True,
                'visible_start_ms': 0,
                'visible_end_ms': 0,
            }
        },
    }
    hud_gen = VisualElementGenerator(game, None, config=config)
    assert hud_gen.get_video_end_ms() == 25000

    elements_at_end = hud_gen.generate_at(25000)
    el = next(
        (e for e in elements_at_end if e.formatted_text == '{{ game_type }}'),
        None,
    )
    assert el is not None
    assert el.alpha == 1.0

    elements_past_end = hud_gen.generate_at(26000)
    el_past = next(
        (e for e in elements_past_end if e.formatted_text == '{{ game_type }}'),
        None,
    )
    assert el_past is not None
    assert el_past.alpha == 1.0


def test_generator_keyframes_integration() -> None:
    """Verifies VisualElementGenerator evaluates keyframe animated properties."""
    from datetime import datetime
    from lfdata.model import LFGame
    from lfdata.video.generator import VisualElementGenerator

    # 1. Create a game with duration 10000 ms
    game = LFGame(
        game_id='test_anim_game',
        timestamp=datetime.now(),
        game_type='SM5',
        duration=10000,
    )

    # 2. Configure game_type with animated x position and font size
    config = {
        'pregame_delay_ms': 2000,
        'elements': {
            'game_type': {
                'enabled': True,
                'x': {
                    'keyframes': [
                        {
                            'time': 0,
                            'reference': 'start_of_game',
                            'value': 0.1,
                        },
                        {
                            'time': 2000,
                            'reference': 'start_of_game',
                            'value': 0.5,
                        },
                    ]
                },
                'y': 0.96,
                'style': {
                    'size': {
                        'keyframes': [
                            {
                                'time': 1000,
                                'reference': 'start_of_video',
                                'value': 10,
                            },
                            {
                                'time': 3000,
                                'reference': 'start_of_video',
                                'value': 20,
                            },
                        ]
                    }
                },
            }
        },
    }

    hud_gen = VisualElementGenerator(game, None, config=config)

    # Test coordinate x at time_ms = 2000 (which is start_of_game + 0)
    # absolute video time 2000 ms is start_of_game + 0
    # Expected resolved x = 0.1
    import pytest

    elements1 = hud_gen.generate_at(2000)
    el_gt1 = next(
        el
        for el in elements1
        if el.element_type == 'text' and el.text and 'Game Type' in el.text
    )
    assert el_gt1.x == pytest.approx(0.1)

    # Test size at time_ms = 2000
    # absolute video time 2000 ms is halfway between size keyframe 1
    # (time 1000, value 10) and size keyframe 2 (time 3000, value 20).
    # Expected resolved size = 15
    assert el_gt1.style.size == 15

    # Test coordinate x at time_ms = 3000 (which is start_of_game + 1000)
    # expected resolved x = 0.3 (halfway between 0.1 and 0.5)
    elements2 = hud_gen.generate_at(3000)
    el_gt2 = next(
        el
        for el in elements2
        if el.element_type == 'text' and el.text and 'Game Type' in el.text
    )
    assert el_gt2.x == pytest.approx(0.3)
    # size at 3000 should be 20
    assert el_gt2.style.size == 20


def test_generator_missile_lock_and_followup() -> None:
    """Verifies that missile locking and follow-up events are tracked."""
    from datetime import datetime
    from unittest.mock import MagicMock
    from lfdata.model import LFGame, GameEvent, LFRole
    from lfdata.video import VisualElementGenerator
    from lfdata.replay.state import LFReplayPlayerState

    game = LFGame(
        game_id='test_missile_lock_game',
        timestamp=datetime.now(),
        game_type='SM5',
    )
    gen = VisualElementGenerator(game, 'Player1')
    gen.entity_id = 'P1'
    gen.entity_names = {
        'P1': 'Player1',
        'P2': 'Player2',
        'P3': 'Player3',
        'B1': 'Base1',
    }

    mock_replay = MagicMock()
    p1_state = LFReplayPlayerState('P1', LFRole.COMMANDER, 0)
    p2_state = LFReplayPlayerState('P2', LFRole.HEAVY, 1)  # Enemy
    p3_state = LFReplayPlayerState('P3', LFRole.SCOUT, 0)  # Teammate
    mock_replay.game_state.players = {
        'P1': p1_state,
        'P2': p2_state,
        'P3': p3_state,
    }
    mock_replay.game_state.teams = {}

    gen.snapshots = [(0, {}, {}), (0, {}, {})]

    # 1. P1 locks enemy P2 at t = 1000ms
    ev1 = GameEvent(
        game_id='test_missile_lock_game',
        time=1000,
        event_type=SM5_EVENT_LOCKING,
        actor_entity_id='P1',
        target_entity_id='P2',
    )
    gen._process_hud_event_triggers(ev1, mock_replay, '')

    assert len(gen.player_event_log) == 1
    assert gen.player_event_log[0].desc == 'Locking Player2'
    assert gen.player_event_log[0].time == 1000
    assert gen.player_event_log[0].event_type == '0300'

    # 2. P1 fires and hits enemy P2 at t = 3000ms (follow-up)
    ev2 = GameEvent(
        game_id='test_missile_lock_game',
        time=3000,
        event_type=SM5_EVENT_MISSILE_DOWN_OPPONENT,
        actor_entity_id='P1',
        target_entity_id='P2',
    )
    gen._process_hud_event_triggers(ev2, mock_replay, '')

    # Verifies lock event was replaced/updated and NO new event was appended
    assert len(gen.player_event_log) == 1
    assert gen.player_event_log[0].desc == 'Locking Player2'
    assert gen.player_event_log[0].follow_up_desc == 'Missiled Player2'
    assert gen.player_event_log[0].follow_up_time == 3000

    # Test multiline rendering before and after follow-up
    # At t = 2000ms: should show locking message
    slots_2000 = gen._get_active_multiline_lines(
        event_list=gen.player_event_log,
        time_ms=2000,
        fade_time_ms=3000,
    )
    assert slots_2000[0] is not None
    assert slots_2000[0].text == 'Locking Player2'

    # At t = 3500ms: should show follow-up missiled message
    slots_3500 = gen._get_active_multiline_lines(
        event_list=gen.player_event_log,
        time_ms=3500,
        fade_time_ms=3000,
    )
    assert slots_3500[0] is not None
    assert slots_3500[0].text == 'Missiled Player2'

    # 3. Enemy P2 locks P1 at t = 5000ms
    ev3 = GameEvent(
        game_id='test_missile_lock_game',
        time=5000,
        event_type=SM5_EVENT_LOCKING,
        actor_entity_id='P2',
        target_entity_id='P1',
    )
    gen._process_hud_event_triggers(ev3, mock_replay, '')

    assert len(gen.player_event_log) == 2
    assert gen.player_event_log[1].desc == 'Locked by Player2'
    assert gen.player_event_log[1].time == 5000

    # 4. Enemy P2 fires and misses at t = 7000ms (follow-up)
    ev4 = GameEvent(
        game_id='test_missile_lock_game',
        time=7000,
        event_type=SM5_EVENT_MISSILE_MISS,
        actor_entity_id='P2',
        target_entity_id=None,
    )
    gen._process_hud_event_triggers(ev4, mock_replay, '')

    # Verifies lock event was replaced/updated
    assert len(gen.player_event_log) == 2
    assert (
        gen.player_event_log[1].follow_up_desc == 'Missile from Player2 MISSES'
    )
    assert gen.player_event_log[1].follow_up_time == 7000

    # At t = 8000ms: should show Missile from Player2 MISSES
    slots_8000 = gen._get_active_multiline_lines(
        event_list=gen.player_event_log,
        time_ms=8000,
        fade_time_ms=3000,
    )
    assert any(
        s is not None and s.text == 'Missile from Player2 MISSES'
        for s in slots_8000
    )

    # 5. P1 locks teammate P3 (FRIENDLY lock) at t = 10000ms
    ev5 = GameEvent(
        game_id='test_missile_lock_game',
        time=10000,
        event_type=SM5_EVENT_LOCKING,
        actor_entity_id='P1',
        target_entity_id='P3',
    )
    gen._process_hud_event_triggers(ev5, mock_replay, '')

    assert len(gen.player_event_log) == 3
    assert gen.player_event_log[2].desc == 'FRIENDLY lock Player3'

    # 6. Teammate P3 locks P1 (FRIENDLY lock by) at t = 12000ms
    ev6 = GameEvent(
        game_id='test_missile_lock_game',
        time=12000,
        event_type=SM5_EVENT_LOCKING,
        actor_entity_id='P3',
        target_entity_id='P1',
    )
    gen._process_hud_event_triggers(ev6, mock_replay, '')

    assert len(gen.player_event_log) == 4
    assert gen.player_event_log[3].desc == 'FRIENDLY lock by Player3'

    # 7. Missile fire without lock event should log normally as new event
    # e.g., P1 fires missile at P2 (no lock logged before it) at t = 20000ms
    ev7 = GameEvent(
        game_id='test_missile_lock_game',
        time=20000,
        event_type=SM5_EVENT_MISSILE_DOWN_OPPONENT,
        actor_entity_id='P1',
        target_entity_id='P2',
    )
    gen._process_hud_event_triggers(ev7, mock_replay, '')
    assert len(gen.player_event_log) == 5
    assert gen.player_event_log[4].desc == 'Missiled Player2'
    assert gen.player_event_log[4].time == 20000
    assert gen.player_event_log[4].follow_up_desc is None


def test_generator_player_events_in_color() -> None:
    """Verifies player_events_in_color config option behavior."""
    from datetime import datetime
    from lfdata.model import LFGame, LFRole
    from lfdata.video import VisualElementGenerator
    from lfdata.replay.state import LFReplayPlayerState, LFReplayTeamState

    game = LFGame(
        game_id='test_color_events_game',
        timestamp=datetime.now(),
        game_type='SM5',
    )
    # Default config (player_events_in_color = True)
    gen = VisualElementGenerator(game, 'Player1')
    gen.entity_id = 'P1'
    gen.entity_names = {'P1': 'Player1', 'P2': 'Player2'}

    players = {
        'P1': LFReplayPlayerState('P1', LFRole.COMMANDER, 0),
        'P2': LFReplayPlayerState('P2', LFRole.HEAVY, 1),
    }
    teams = {
        0: LFReplayTeamState(0, 'Fire', '#ff0000'),
        1: LFReplayTeamState(1, 'Earth', '#00ff00'),
    }

    # Generate with default (True)
    elements = []
    gen._add_event_hud_elements(elements, players, teams, 1000)

    # Scroller element should have player_to_color mapping
    scroller = next(
        el for el in elements if el.element_type == 'event_scroller'
    )
    assert scroller.player_to_color == {
        'Player1': '#ff0000',
        'Player2': '#00ff00',
    }

    # Now verify with player_events_in_color = False
    config_disabled = {'player_events_in_color': False}
    gen_disabled = VisualElementGenerator(
        game, 'Player1', config=config_disabled
    )
    gen_disabled.entity_id = 'P1'
    gen_disabled.entity_names = {'P1': 'Player1', 'P2': 'Player2'}

    elements_disabled = []
    gen_disabled._add_event_hud_elements(
        elements_disabled, players, teams, 1000
    )

    # Scroller should still have the mapping
    scroller_disabled = next(
        el for el in elements_disabled if el.element_type == 'event_scroller'
    )
    assert scroller_disabled.player_to_color == {
        'Player1': '#ff0000',
        'Player2': '#00ff00',
    }


def test_generator_show_hit_points_in_events() -> None:
    """Verifies prepending colored HP boxes in player events."""
    from datetime import datetime
    from unittest.mock import MagicMock
    from lfdata.model import LFGame, GameEvent, LFRole
    from lfdata.video import VisualElementGenerator
    from lfdata.replay.state import LFReplayPlayerState, LFReplayTeamState

    game = LFGame(
        game_id='test_hp_events_game',
        timestamp=datetime.now(),
        game_type='SM5',
    )
    gen = VisualElementGenerator(game, 'Player1')
    gen.entity_id = 'P1'
    gen.entity_names = {'P1': 'Player1', 'P2': 'Player2'}

    mock_replay = MagicMock()
    # P1 (Commander, max_hp = 3) on team 0
    p1_state = LFReplayPlayerState('P1', LFRole.COMMANDER, 0)
    p1_state.hp = 2
    # P2 (Heavy, max_hp = 3) on team 1
    p2_state = LFReplayPlayerState('P2', LFRole.HEAVY, 1)
    p2_state.hp = 1
    mock_replay.game_state.players = {'P1': p1_state, 'P2': p2_state}

    t0 = LFReplayTeamState(0, 'Fire', '#ff0000')
    t1 = LFReplayTeamState(1, 'Earth', '#00ff00')
    mock_replay.game_state.teams = {0: t0, 1: t1}

    gen.snapshots = [(0, {}, {}), (0, {}, {})]

    # 1. P2 zaps P1 (P1 gets zapped, target is P1, max HP 3, HP 2 -> '■■□')
    ev1 = GameEvent(
        game_id='test_hp_events_game',
        time=1000,
        event_type=SM5_EVENT_DAMAGED_OPPONENT,
        actor_entity_id='P2',
        target_entity_id='P1',
    )
    gen._process_hud_event_triggers(ev1, mock_replay, '')

    assert len(gen.player_event_log) == 1
    # Check that '■■□' was prepended to 'Zapped by Player2'
    assert gen.player_event_log[0].desc == '■■□ Zapped by Player2'
    assert gen.player_event_log[0].target_color_override == {'■■□': '#ff0000'}

    # 2. P1 zaps P2 (P1 zaps someone, target is P2, max HP 3, HP 1 -> '■□□')
    ev2 = GameEvent(
        game_id='test_hp_events_game',
        time=2000,
        event_type=SM5_EVENT_DAMAGED_OPPONENT,
        actor_entity_id='P1',
        target_entity_id='P2',
    )
    gen._process_hud_event_triggers(ev2, mock_replay, '')

    assert len(gen.player_event_log) == 2
    assert gen.player_event_log[1].desc == '■□□ Zapped Player2'
    assert gen.player_event_log[1].target_color_override == {'■□□': '#00ff00'}

    # 3. Disable show_hit_points_in_events and check no boxes are prepended
    config_disabled = {'show_hit_points_in_events': False}
    gen_disabled = VisualElementGenerator(
        game, 'Player1', config=config_disabled
    )
    gen_disabled.entity_id = 'P1'
    gen_disabled.entity_names = {'P1': 'Player1', 'P2': 'Player2'}
    gen_disabled.snapshots = [(0, {}, {}), (0, {}, {})]

    ev3 = GameEvent(
        game_id='test_hp_events_game',
        time=3000,
        event_type=SM5_EVENT_DAMAGED_OPPONENT,
        actor_entity_id='P1',
        target_entity_id='P2',
    )
    gen_disabled._process_hud_event_triggers(ev3, mock_replay, '')
    assert len(gen_disabled.player_event_log) == 1
    assert gen_disabled.player_event_log[0].desc == 'Zapped Player2'
    assert gen_disabled.player_event_log[0].target_color_override is None


def test_generator_bundle_zap_events() -> None:
    """Verifies that consecutive zaps by the same player are bundled."""
    from datetime import datetime
    from unittest.mock import MagicMock
    from lfdata.model import LFGame, GameEvent, LFRole
    from lfdata.video import VisualElementGenerator
    from lfdata.replay.state import LFReplayPlayerState, LFReplayTeamState

    game = LFGame(
        game_id='test_bundle_zap_game',
        timestamp=datetime.now(),
        game_type='SM5',
    )
    # 1. Enable bundling (default)
    gen = VisualElementGenerator(game, 'Player1')
    gen.entity_id = 'P1'
    gen.entity_names = {'P1': 'Player1', 'P2': 'Player2', 'P3': 'Player3'}

    mock_replay = MagicMock()
    p1_state = LFReplayPlayerState('P1', LFRole.COMMANDER, 0)
    p1_state.hp = 3
    p2_state = LFReplayPlayerState('P2', LFRole.HEAVY, 1)
    p2_state.hp = 3
    p3_state = LFReplayPlayerState('P3', LFRole.COMMANDER, 1)
    p3_state.hp = 2
    mock_replay.game_state.players = {
        'P1': p1_state,
        'P2': p2_state,
        'P3': p3_state,
    }

    t0 = LFReplayTeamState(0, 'Fire', '#ff0000')
    t1 = LFReplayTeamState(1, 'Earth', '#00ff00')
    mock_replay.game_state.teams = {0: t0, 1: t1}

    gen.snapshots = [(0, {}, {}), (0, {}, {})]

    # First zap: P1 zaps P2 (P2 max_hp 3, hp 2) at time 1000
    p2_state.hp = 2
    ev1 = GameEvent(
        game_id='test_bundle_zap_game',
        time=1000,
        event_type=SM5_EVENT_DAMAGED_OPPONENT,
        actor_entity_id='P1',
        target_entity_id='P2',
    )
    gen._process_hud_event_triggers(ev1, mock_replay, '')

    assert len(gen.player_event_log) == 1
    assert gen.player_event_log[0].desc == '■■□ Zapped Player2'

    # Second zap: P1 zaps P2 again (P2 max_hp 3, hp 1) at time 2000
    p2_state.hp = 1
    ev2 = GameEvent(
        game_id='test_bundle_zap_game',
        time=2000,
        event_type=SM5_EVENT_DAMAGED_OPPONENT,
        actor_entity_id='P1',
        target_entity_id='P2',
    )
    gen._process_hud_event_triggers(ev2, mock_replay, '')

    # Should NOT add a new entry, should bundle in the first one
    assert len(gen.player_event_log) == 1
    assert gen.player_event_log[0].zap_count == 2

    # Now verify that at time 1500 (before second zap),
    # we get '■■□ Zapped Player2'
    slots_1500 = gen._get_active_multiline_lines(
        event_list=gen.player_event_log,
        time_ms=1500,
        fade_time_ms=3000,
    )
    assert slots_1500[0] is not None
    assert slots_1500[0].text == '■■□ Zapped Player2'
    assert slots_1500[0].target_color_override == {'■■□': '#00ff00'}

    slots_2000 = gen._get_active_multiline_lines(
        event_list=gen.player_event_log,
        time_ms=2000,
        fade_time_ms=3000,
    )
    assert slots_2000[0] is not None
    assert slots_2000[0].text == '■□□ Zapped x2 Player2'
    assert slots_2000[0].target_color_override == {'■□□': '#00ff00'}

    # Third zap: P1 zaps P3 (different player) at time 3000
    p3_state.hp = 2
    ev3 = GameEvent(
        game_id='test_bundle_zap_game',
        time=3000,
        event_type=SM5_EVENT_DAMAGED_OPPONENT,
        actor_entity_id='P1',
        target_entity_id='P3',
    )
    gen._process_hud_event_triggers(ev3, mock_replay, '')

    # Should add a new entry because it's a different target
    assert len(gen.player_event_log) == 2
    assert gen.player_event_log[1].desc == '■■□ Zapped Player3'

    # 2. Verify with bundling disabled
    config_disabled = {'bundle_zap_events': False}
    gen_disabled = VisualElementGenerator(
        game, 'Player1', config=config_disabled
    )
    gen_disabled.entity_id = 'P1'
    gen_disabled.entity_names = {'P1': 'Player1', 'P2': 'Player2'}
    gen_disabled.snapshots = [(0, {}, {}), (0, {}, {})]

    # Zap twice consecutively
    p2_state.hp = 2
    gen_disabled._process_hud_event_triggers(ev1, mock_replay, '')
    p2_state.hp = 1
    gen_disabled._process_hud_event_triggers(ev2, mock_replay, '')

    assert len(gen_disabled.player_event_log) == 2
    assert gen_disabled.player_event_log[0].desc == '■■□ Zapped Player2'
    assert gen_disabled.player_event_log[1].desc == '■□□ Zapped Player2'


def test_generator_start_time_offset() -> None:
    """Verifies that visible_start_ms is calculated relative to offsets."""
    from datetime import datetime
    from lfdata.model import LFGame
    from lfdata.video import VisualElementGenerator

    game = LFGame(
        game_id='test_offset_game',
        timestamp=datetime.now(),
        game_type='SM5',
        duration=100000,
    )
    # pregame_delay_ms = 5000, game duration = 100000
    config = {
        'pregame_delay_ms': 5000,
        'elements': {
            'el_video': {
                'enabled': True,
                'start_time_offset': 'beginning of video',
                'end_time_offset': 'beginning of video',
                'visible_start_ms': 1000,
                'visible_end_ms': 20000,
            },
            'el_game': {
                'enabled': True,
                'start_time_offset': 'beginning of game',
                'end_time_offset': 'beginning of game',
                'visible_start_ms': 1000,
                'visible_end_ms': 20000,
            },
            'el_end': {
                'enabled': True,
                'start_time_offset': 'end of game',
                'end_time_offset': 'end of game',
                'visible_start_ms': -1000,
                'visible_end_ms': 5000,
            },
            'el_default': {
                'enabled': True,
                'visible_start_ms': 1000,
            },
        },
    }
    gen = VisualElementGenerator(game, config=config)

    # 1. beginning of video offset (offset = 0)
    # visible_start_ms = 1000, visible_end_ms = 20000
    el_video = gen._create_ui_element('el_video', element_type='text')
    assert el_video.visible_start_ms == 1000
    assert el_video.visible_end_ms == 20000

    # 2. beginning of game offset (offset = 5000)
    # visible_start_ms = 1000 + 5000 = 6000
    # visible_end_ms = 20000 + 5000 = 25000
    el_game = gen._create_ui_element('el_game', element_type='text')
    assert el_game.visible_start_ms == 6000
    assert el_game.visible_end_ms == 25000

    # 3. end of game offset (offset = 5000 + 100000 = 105000)
    # visible_start_ms = -1000 + 105000 = 104000
    # visible_end_ms = 5000 + 105000 = 110000
    el_end = gen._create_ui_element('el_end', element_type='text')
    assert el_end.visible_start_ms == 104000
    assert el_end.visible_end_ms == 110000

    # 4. default offset is beginning of video
    # visible_start_ms = 1000, visible_end_ms = video_end_ms
    el_default = gen._create_ui_element('el_default', element_type='text')
    assert el_default.visible_start_ms == 1000


def test_generator_end_time_offset() -> None:
    from datetime import datetime
    from lfdata.model import LFGame
    from lfdata.video import VisualElementGenerator

    game = LFGame(
        game_id='test_offset_game',
        timestamp=datetime.now(),
        game_type='SM5',
        duration=100000,
    )
    # pregame_delay_ms = 5000, game duration = 100000
    config = {
        'pregame_delay_ms': 5000,
        'elements': {
            'el_default': {
                'enabled': True,
                'visible_end_ms': 20000,
            },
            'el_video': {
                'enabled': True,
                'end_time_offset': 'beginning of video',
                'visible_end_ms': 20000,
            },
            'el_game': {
                'enabled': True,
                'end_time_offset': 'beginning of game',
                'visible_end_ms': 20000,
            },
            'el_end': {
                'enabled': True,
                'end_time_offset': 'end of game',
                'visible_end_ms': -5000,
            },
            'el_default_zero': {
                'enabled': True,
                'visible_end_ms': 0,
            },
            'el_video_zero': {
                'enabled': True,
                'end_time_offset': 'beginning of video',
                'visible_end_ms': 0,
            },
            'el_end_zero': {
                'enabled': True,
                'end_time_offset': 'end of game',
                'visible_end_ms': 0,
            },
        },
    }
    gen = VisualElementGenerator(game, config=config)

    # 1. default offset is beginning of game (offset = 5000)
    # visible_end_ms = 20000 + 5000 = 25000
    el_default = gen._create_ui_element('el_default', element_type='text')
    assert el_default.visible_end_ms == 25000

    # 2. beginning of video offset (offset = 0)
    # visible_end_ms = 20000 + 0 = 20000
    el_video = gen._create_ui_element('el_video', element_type='text')
    assert el_video.visible_end_ms == 20000

    # 3. beginning of game offset (offset = 5000)
    # visible_end_ms = 20000 + 5000 = 25000
    el_game = gen._create_ui_element('el_game', element_type='text')
    assert el_game.visible_end_ms == 25000

    # 4. end of game offset (offset = 5000 + 100000 = 105000)
    # visible_end_ms = -5000 + 105000 = 100000
    el_end = gen._create_ui_element('el_end', element_type='text')
    assert el_end.visible_end_ms == 100000

    # 5. default (beginning of game) offset with 0 -> video_end_ms
    # 100000 duration + 10000 extra + 5000 pregame = 115000 ms
    el_default_zero = gen._create_ui_element(
        'el_default_zero', element_type='text'
    )
    assert el_default_zero.visible_end_ms == 115000

    # 6. beginning of video offset with 0 -> 0 + 0 = 0
    el_video_zero = gen._create_ui_element('el_video_zero', element_type='text')
    assert el_video_zero.visible_end_ms == 0

    # 7. end of game offset with 0 -> 0 + 105000 = 105000
    el_end_zero = gen._create_ui_element('el_end_zero', element_type='text')
    assert el_end_zero.visible_end_ms == 105000


def test_generator_float_font_size() -> None:
    """Verifies that floating-point font sizes resolve correctly."""
    from datetime import datetime
    from lfdata.model import LFGame
    from lfdata.video import VisualElementGenerator
    from lfdata.video.renderer import VideoGenerator as VideoFrameRenderer

    game = LFGame(
        game_id='test_float_font_game',
        timestamp=datetime.now(),
        game_type='SM5',
        duration=10000,
    )
    config = {
        'elements': {
            'el_float': {
                'enabled': True,
                'style': {
                    'size': 20.5,
                },
            },
        },
    }
    gen = VisualElementGenerator(game, config=config)
    el = gen._create_ui_element('el_float', element_type='text')
    assert el is not None
    assert el.style.size == 20.5

    # Run renderer mock verification to ensure it accepts floats
    renderer = VideoFrameRenderer(game)
    # Test text font loading with float size
    font = renderer._load_text_font('GoogleSans-Bold', 'normal', 20.5)
    assert font is not None


def test_generator_player_events_max_lines_and_fade_duration() -> None:
    from datetime import datetime
    from lfdata.model import LFGame, LFRole
    from lfdata.video import VisualElementGenerator
    from lfdata.replay.state import LFReplayPlayerState, LFReplayTeamState

    game = LFGame(
        game_id='test_max_lines_game',
        timestamp=datetime.now(),
        game_type='SM5',
    )
    # Configure custom max_lines and fade_duration
    config = {
        'elements': {
            'player_events': {
                'enabled': True,
                'max_lines': 5,
                'fade_duration': 2.0,
            }
        }
    }
    gen = VisualElementGenerator(game, 'Player1', config=config)
    gen.entity_id = 'P1'
    gen.entity_names = {'P1': 'Player1', 'P2': 'Player2'}

    players = {
        'P1': LFReplayPlayerState('P1', LFRole.COMMANDER, 0),
        'P2': LFReplayPlayerState('P2', LFRole.HEAVY, 1),
    }
    teams = {
        0: LFReplayTeamState(0, 'Fire', '#ff0000'),
        1: LFReplayTeamState(1, 'Earth', '#00ff00'),
    }

    # Simulate some player events log entries to fill lines
    from lfdata.video.element import LFPlayerEventLogEntry

    gen.player_event_log = [
        LFPlayerEventLogEntry(time=1000, desc='Zap Player2'),
        LFPlayerEventLogEntry(time=1100, desc='Zap Player2'),
        LFPlayerEventLogEntry(time=1200, desc='Zap Player2'),
        LFPlayerEventLogEntry(time=1300, desc='Zap Player2'),
        LFPlayerEventLogEntry(time=1400, desc='Zap Player2'),
    ]

    elements: list = []
    # Call at time 2000. All events from 1000-1400 are active.
    gen._add_event_hud_elements(elements, players, teams, 2000)

    # Since max_lines is 5, we should see 5 player_events elements
    player_evs = [
        el
        for el in elements
        if el.element_type == 'text' and el.text == 'Zap Player2'
    ]
    assert len(player_evs) == 5

    # Check fade duration timing logic for these elements.
    # Since fade_duration is 2.0s (2000ms), and fade_time is 3000ms:
    # Event 5 starts at 1400 -> end at 4400.
    # At time 2000: elapsed = 600.
    # elapsed < total_ms - fade_duration_ms (600 < 3000 - 2000 = 1000):
    # it must have alpha = 1.0!
    assert player_evs[4].alpha == 1.0


def test_penalty_player_event_and_downtime() -> None:
    """Verifies focus player penalty player event, downtime bar, and lives."""
    game = LFGame(
        game_id='test_penalty_game',
        timestamp=datetime.now(),
        game_type='SM5',
        duration=20000,
    )
    game.penalty = -1000

    t1 = GameTeam(
        game_id='test_penalty_game',
        team_index=0,
        desc='Fire Team',
        color_enum=11,
        color_desc='Fire',
        color_rgb='#FF5000',
    )
    t2 = GameTeam(
        game_id='test_penalty_game',
        team_index=1,
        desc='Earth Team',
        color_enum=1,
        color_desc='Earth',
        color_rgb='#00FF00',
    )
    game.teams = [t1, t2]

    p1 = GameEntity(
        game_id='test_penalty_game',
        entity_id='P1',
        type='player',
        desc='Player1',
        team_index=0,
        level=1,
        category=3,
        battlesuit='Suit1',
    )
    p2 = GameEntity(
        game_id='test_penalty_game',
        entity_id='P2',
        type='player',
        desc='Player2',
        team_index=1,
        level=1,
        category=1,
        battlesuit='Suit2',
    )
    game.entities = [p1, p2]

    events = [
        # Other player receives penalty at 1000 ms
        GameEvent(
            game_id='test_penalty_game',
            time=1000,
            event_type=SM5_EVENT_PENALTY,
            actor_entity_id='P2',
            action='penalty',
            raw_message='',
        ),
        # Focus player receives penalty at 3000 ms
        GameEvent(
            game_id='test_penalty_game',
            time=3000,
            event_type=SM5_EVENT_PENALTY,
            actor_entity_id='P1',
            action='penalty',
            raw_message='',
        ),
    ]
    game.events = events

    hud_gen = VisualElementGenerator(game, player_name='Player1')

    # Focus player's event log should only have P1's penalty
    assert len(hud_gen.player_event_log) == 1
    pen_event = hud_gen.player_event_log[0]
    assert pen_event.time == 3000
    assert pen_event.desc == 'Received a penalty'
    assert pen_event.event_type == '0600'
    assert pen_event.actor_id == 'P1'

    # Focus player's hit borders should have yellow border for penalty at 3000ms
    assert len(hud_gen.hit_borders) == 1
    hb = hud_gen.hit_borders[0]
    assert hb.start_ms == 3000
    assert hb.duration_ms == 1000
    assert hb.tint_hex == '#ffff00'

    # At 2000 ms: P1 is active (not down)
    elements_at_2000 = hud_gen.generate_at(2000)
    assert not any(el.element_type == 'downtime_bar' for el in elements_at_2000)
    assert not any(
        el.element_type == 'text' and el.text == 'Received a penalty'
        for el in elements_at_2000
    )

    # At 5000 ms (2000 ms into 8s downtime):
    # P1 is down: safe for 2000 ms more, resettable for 4000 ms
    elements_at_5000 = hud_gen.generate_at(5000)
    dt_bar = next(
        (el for el in elements_at_5000 if el.element_type == 'downtime_bar'),
        None,
    )
    assert dt_bar is not None
    assert dt_bar.safe_ms == 2000
    assert dt_bar.resettable_ms == 4000

    # "Received a penalty" text element should be present
    text_el = next(
        (
            el
            for el in elements_at_5000
            if el.element_type == 'text' and el.text == 'Received a penalty'
        ),
        None,
    )
    assert text_el is not None

    # Lives counter should not be decremented (Scout starts with 15 lives)
    lives_counter = next(
        (
            el
            for el in elements_at_5000
            if el.element_type == 'counter' and el.icon == 'lives'
        ),
        None,
    )
    assert lives_counter is not None
    assert lives_counter.current_value == 15

    # At 12000 ms (downtime ended at 11000 ms):
    elements_at_12000 = hud_gen.generate_at(12000)
    assert not any(
        el.element_type == 'downtime_bar' for el in elements_at_12000
    )
    assert not any(
        el.element_type == 'text' and el.text == 'Received a penalty'
        for el in elements_at_12000
    )


def test_laserball_generator_events_and_scoreboard():
    game = LFGame(
        game_id='lb_vid_test',
        timestamp=datetime.now(),
        game_type='Laserball',
        duration=60000,
    )
    game.entities = [
        GameEntity(
            game_id='lb_vid_test',
            entity_id='P1',
            type='player',
            desc='Alpha',
            team_index=0,
        ),
        GameEntity(
            game_id='lb_vid_test',
            entity_id='P2',
            type='player',
            desc='Beta',
            team_index=0,
        ),
        GameEntity(
            game_id='lb_vid_test',
            entity_id='P3',
            type='player',
            desc='Gamma',
            team_index=1,
        ),
    ]
    game.teams = [
        GameTeam(
            game_id='lb_vid_test',
            team_index=0,
            desc='Red Team',
            color_enum=0,
            color_desc='Red',
            color_rgb='#FF0000',
        ),
        GameTeam(
            game_id='lb_vid_test',
            team_index=1,
            desc='Blue Team',
            color_enum=1,
            color_desc='Blue',
            color_rgb='#0000FF',
        ),
    ]
    game.events = [
        GameEvent(
            time=1000,
            event_type=LASERBALL_EVENT_ROUND_START,
            action='* Round Start *',
        ),
        GameEvent(
            time=2000,
            event_type=LASERBALL_EVENT_GETS_BALL,
            actor_entity_id='P1',
        ),
        GameEvent(
            time=3000,
            event_type=LASERBALL_EVENT_PASS,
            actor_entity_id='P1',
            target_entity_id='P2',
        ),
        GameEvent(
            time=4000,
            event_type=LASERBALL_EVENT_STEAL,
            actor_entity_id='P3',
            target_entity_id='P2',
        ),
        GameEvent(
            time=5000,
            event_type=LASERBALL_EVENT_BLOCK,
            actor_entity_id='P1',
            target_entity_id='P3',
        ),
        GameEvent(
            time=6000,
            event_type=LASERBALL_EVENT_CLEAR,
            actor_entity_id='P1',
            target_entity_id='P2',
        ),
        GameEvent(
            time=7000, event_type=LASERBALL_EVENT_GOAL, actor_entity_id='P2'
        ),
        GameEvent(
            time=8000,
            event_type=LASERBALL_EVENT_ROUND_END,
            action='* Round End *',
        ),
        GameEvent(
            time=9000, event_type=SM5_EVENT_PENALTY, actor_entity_id='P1'
        ),
    ]

    hud_gen = VisualElementGenerator(game=game, player_name='Alpha')

    # Check global important events
    important = [ev for ev in hud_gen.event_log if ev.is_important]
    assert len(important) == 3
    assert important[0].desc == 'ROUND STARTS'
    assert important[0].time == 1000
    assert important[1].desc == 'Beta scored a goal'
    assert important[1].time == 7000
    assert important[2].desc == 'ROUND END'
    assert important[2].time == 8000

    # Check player events for Alpha (P1)
    p_evs = [ev.desc for ev in hud_gen.player_event_log]
    assert 'Passed ball to Beta' in p_evs
    assert 'Blocked Gamma' in p_evs
    assert 'Cleared ball to Beta' in p_evs
    assert 'Received a penalty' in p_evs

    # Generate at 2500ms when P1 has the ball
    elements = hud_gen.generate_at(2500)
    sb_el = next(el for el in elements if el.element_type == 'scoreboard')
    red_team = next(t for t in sb_el.scoreboard_data.teams if t.team_index == 0)
    p1_data = next(p for p in red_team.players if p.codename == 'Alpha')
    assert p1_data.has_ball is True

    # At 7500ms, P2 scored a goal
    elements_7500 = hud_gen.generate_at(7500)
    sb_7500 = next(
        el for el in elements_7500 if el.element_type == 'scoreboard'
    )
    red_7500 = next(
        t for t in sb_7500.scoreboard_data.teams if t.team_index == 0
    )
    assert red_7500.team_score == 1
    assert red_7500.totals.goals == 1
    p2_data = next(p for p in red_7500.players if p.codename == 'Beta')
    assert p2_data.goals == 1
    assert p2_data.has_ball is False


def test_laserball_player_events_target_view():
    game = LFGame(
        game_id='lb_vid_target',
        timestamp=datetime.now(),
        game_type='Laserball',
        duration=60000,
    )
    game.entities = [
        GameEntity(
            game_id='lb_vid_target',
            entity_id='P1',
            type='player',
            desc='Alpha',
            team_index=0,
        ),
        GameEntity(
            game_id='lb_vid_target',
            entity_id='P2',
            type='player',
            desc='Beta',
            team_index=0,
        ),
        GameEntity(
            game_id='lb_vid_target',
            entity_id='P3',
            type='player',
            desc='Gamma',
            team_index=1,
        ),
    ]
    game.teams = [
        GameTeam(
            game_id='lb_vid_target',
            team_index=0,
            desc='Red Team',
            color_enum=0,
            color_desc='Red',
            color_rgb='#FF0000',
        ),
        GameTeam(
            game_id='lb_vid_target',
            team_index=1,
            desc='Blue Team',
            color_enum=1,
            color_desc='Blue',
            color_rgb='#0000FF',
        ),
    ]
    game.events = [
        GameEvent(
            time=1000,
            event_type=LASERBALL_EVENT_GETS_BALL,
            actor_entity_id='P2',
        ),
        GameEvent(
            time=2000,
            event_type=LASERBALL_EVENT_PASS,
            actor_entity_id='P2',
            target_entity_id='P1',
        ),
        GameEvent(
            time=3000,
            event_type=LASERBALL_EVENT_STEAL,
            actor_entity_id='P3',
            target_entity_id='P1',
        ),
        GameEvent(
            time=4000,
            event_type=LASERBALL_EVENT_BLOCK,
            actor_entity_id='P3',
            target_entity_id='P1',
        ),
        GameEvent(
            time=5000,
            event_type=LASERBALL_EVENT_CLEAR,
            actor_entity_id='P2',
            target_entity_id='P1',
        ),
        GameEvent(
            time=6000, event_type=LASERBALL_EVENT_GOAL, actor_entity_id='P1'
        ),
    ]

    hud_gen = VisualElementGenerator(game=game, player_name='Alpha')
    p_evs = [ev.desc for ev in hud_gen.player_event_log]
    assert 'Ball passed by Beta' in p_evs
    assert 'Ball stolen by Gamma' in p_evs
    assert 'Blocked by Gamma' in p_evs
    assert 'Cleared ball by Beta' in p_evs
    assert 'SCORED A GOAL' in p_evs


def test_player_events_base_zap_and_destroy() -> None:
    game = LFGame(
        game_id='sm5_base_events',
        game_type='SM5',
        duration=60000,
    )
    p1 = GameEntity(
        game_id='sm5_base_events',
        entity_id='P1',
        type='player',
        desc='Player1',
        team_index=0,
        category=1,
    )
    p2 = GameEntity(
        game_id='sm5_base_events',
        entity_id='P2',
        type='player',
        desc='Player2',
        team_index=1,
        category=2,
    )
    base = GameEntity(
        game_id='sm5_base_events',
        entity_id='B1',
        type='base',
        desc='Earth Base',
        team_index=1,
    )
    game.entities = [p1, p2, base]
    game.teams = [
        GameTeam(
            game_id='sm5_base_events',
            team_index=0,
            desc='Fire Team',
            color_enum=11,
            color_desc='Fire',
            color_rgb='#FF5000',
        ),
        GameTeam(
            game_id='sm5_base_events',
            team_index=1,
            desc='Earth Team',
            color_enum=12,
            color_desc='Earth',
            color_rgb='#00FF00',
        ),
    ]
    game.events = [
        GameEvent(
            time=1000,
            event_type=SM5_EVENT_HIT_BASE,
            actor_entity_id='P1',
            target_entity_id='B1',
        ),
        GameEvent(
            time=2000,
            event_type=SM5_EVENT_HIT_BASE,
            actor_entity_id='P2',
            target_entity_id='B1',
        ),
        GameEvent(
            time=3000,
            event_type=SM5_EVENT_DESTROY_BASE,
            actor_entity_id='P2',
            target_entity_id='B1',
        ),
        GameEvent(
            time=4000,
            event_type=SM5_EVENT_DESTROY_BASE,
            actor_entity_id='P1',
            target_entity_id='B1',
        ),
    ]

    hud_gen = VisualElementGenerator(game=game, player_name='Player1')
    assert len(hud_gen.player_event_log) == 1
    log_entry = hud_gen.player_event_log[0]
    assert log_entry.time == 1000
    assert log_entry.desc == 'Zapped base Earth Base'
    assert log_entry.actor_id == 'P1'
    assert log_entry.target_id == 'B1'
    assert log_entry.event_type == '0203'
    assert len(log_entry.updates) == 1
    assert log_entry.updates[0].time == 4000
    assert log_entry.updates[0].desc == 'Destroyed base Earth Base'


def test_player_events_base_zap_consecutive_replacements() -> None:
    game = LFGame(
        game_id='sm5_base_bundle',
        game_type='SM5',
        duration=60000,
    )
    p1 = GameEntity(
        game_id='sm5_base_bundle',
        entity_id='P1',
        type='player',
        desc='Player1',
        team_index=0,
        category=1,
    )
    base = GameEntity(
        game_id='sm5_base_bundle',
        entity_id='B1',
        type='base',
        desc='Earth Base',
        team_index=1,
    )
    game.entities = [p1, base]
    game.teams = [
        GameTeam(
            game_id='sm5_base_bundle',
            team_index=0,
            desc='Fire Team',
            color_enum=11,
            color_desc='Fire',
            color_rgb='#FF5000',
        ),
        GameTeam(
            game_id='sm5_base_bundle',
            team_index=1,
            desc='Earth Team',
            color_enum=12,
            color_desc='Earth',
            color_rgb='#00FF00',
        ),
    ]
    game.events = [
        GameEvent(
            time=1000,
            event_type=SM5_EVENT_HIT_BASE,
            actor_entity_id='P1',
            target_entity_id='B1',
        ),
        GameEvent(
            time=3000,
            event_type=SM5_EVENT_HIT_BASE,
            actor_entity_id='P1',
            target_entity_id='B1',
        ),
        GameEvent(
            time=6000,
            event_type=SM5_EVENT_HIT_BASE,
            actor_entity_id='P1',
            target_entity_id='B1',
        ),
        GameEvent(
            time=9000,
            event_type=SM5_EVENT_DESTROY_BASE,
            actor_entity_id='P1',
            target_entity_id='B1',
        ),
    ]

    hud_gen = VisualElementGenerator(game=game, player_name='Player1')
    assert len(hud_gen.player_event_log) == 1
    log_entry = hud_gen.player_event_log[0]
    assert log_entry.time == 1000
    assert log_entry.desc == 'Zapped base Earth Base'
    assert len(log_entry.updates) == 3
    assert log_entry.updates[0].time == 3000
    assert log_entry.updates[0].desc == '2x Zapped base Earth Base'
    assert log_entry.updates[1].time == 6000
    assert log_entry.updates[1].desc == '3x Zapped base Earth Base'
    assert log_entry.updates[2].time == 9000
    assert log_entry.updates[2].desc == 'Destroyed base Earth Base'

    # Check rendered text across the timeline
    def get_first_event_text(time_ms: int) -> str | None:
        elements = hud_gen.generate_at(time_ms)
        for el in elements:
            if (
                el.element_type == 'text'
                and el.text
                and 'Earth Base' in el.text
            ):
                return el.text
        return None

    assert get_first_event_text(2000) == 'Zapped base Earth Base'
    assert get_first_event_text(4000) == '2x Zapped base Earth Base'
    assert get_first_event_text(7000) == '3x Zapped base Earth Base'
    assert get_first_event_text(10000) == 'Destroyed base Earth Base'


def test_player_events_base_zap_exceeds_window() -> None:
    game = LFGame(
        game_id='sm5_base_window',
        game_type='SM5',
        duration=60000,
    )
    p1 = GameEntity(
        game_id='sm5_base_window',
        entity_id='P1',
        type='player',
        desc='Player1',
        team_index=0,
        category=1,
    )
    base = GameEntity(
        game_id='sm5_base_window',
        entity_id='B1',
        type='base',
        desc='Earth Base',
        team_index=1,
    )
    game.entities = [p1, base]
    game.teams = [
        GameTeam(
            game_id='sm5_base_window',
            team_index=0,
            desc='Fire Team',
            color_enum=11,
            color_desc='Fire',
            color_rgb='#FF5000',
        ),
        GameTeam(
            game_id='sm5_base_window',
            team_index=1,
            desc='Earth Team',
            color_enum=12,
            color_desc='Earth',
            color_rgb='#00FF00',
        ),
    ]
    # Zap 1 at 1000, Zap 2 at 10000 (>8000ms), Zap 3 at 12000 (<=8000ms)
    game.events = [
        GameEvent(
            time=1000,
            event_type=SM5_EVENT_HIT_BASE,
            actor_entity_id='P1',
            target_entity_id='B1',
        ),
        GameEvent(
            time=10000,
            event_type=SM5_EVENT_HIT_BASE,
            actor_entity_id='P1',
            target_entity_id='B1',
        ),
        GameEvent(
            time=12000,
            event_type=SM5_EVENT_DESTROY_BASE,
            actor_entity_id='P1',
            target_entity_id='B1',
        ),
    ]

    hud_gen = VisualElementGenerator(game=game, player_name='Player1')
    assert len(hud_gen.player_event_log) == 2
    assert hud_gen.player_event_log[0].time == 1000
    assert hud_gen.player_event_log[0].desc == 'Zapped base Earth Base'
    assert len(hud_gen.player_event_log[0].updates) == 0

    assert hud_gen.player_event_log[1].time == 10000
    assert hud_gen.player_event_log[1].desc == 'Zapped base Earth Base'
    assert len(hud_gen.player_event_log[1].updates) == 1
    assert hud_gen.player_event_log[1].updates[0].time == 12000
    assert (
        hud_gen.player_event_log[1].updates[0].desc
        == 'Destroyed base Earth Base'
    )


def test_player_events_base_zap_bundle_disabled() -> None:
    game = LFGame(
        game_id='sm5_base_nobundle',
        game_type='SM5',
        duration=60000,
    )
    p1 = GameEntity(
        game_id='sm5_base_nobundle',
        entity_id='P1',
        type='player',
        desc='Player1',
        team_index=0,
        category=1,
    )
    base = GameEntity(
        game_id='sm5_base_nobundle',
        entity_id='B1',
        type='base',
        desc='Earth Base',
        team_index=1,
    )
    game.entities = [p1, base]
    game.teams = [
        GameTeam(
            game_id='sm5_base_nobundle',
            team_index=0,
            desc='Fire Team',
            color_enum=11,
            color_desc='Fire',
            color_rgb='#FF5000',
        ),
        GameTeam(
            game_id='sm5_base_nobundle',
            team_index=1,
            desc='Earth Team',
            color_enum=12,
            color_desc='Earth',
            color_rgb='#00FF00',
        ),
    ]
    game.events = [
        GameEvent(
            time=1000,
            event_type=SM5_EVENT_HIT_BASE,
            actor_entity_id='P1',
            target_entity_id='B1',
        ),
        GameEvent(
            time=2000,
            event_type=SM5_EVENT_HIT_BASE,
            actor_entity_id='P1',
            target_entity_id='B1',
        ),
    ]

    hud_gen = VisualElementGenerator(
        game=game,
        player_name='Player1',
        config={'bundle_zap_events': False},
    )
    assert len(hud_gen.player_event_log) == 2
    assert hud_gen.player_event_log[0].desc == 'Zapped base Earth Base'
    assert hud_gen.player_event_log[1].desc == 'Zapped base Earth Base'


def test_player_events_base_missile() -> None:
    game = LFGame(
        game_id='sm5_base_missile',
        game_type='SM5',
        duration=60000,
    )
    p1 = GameEntity(
        game_id='sm5_base_missile',
        entity_id='P1',
        type='player',
        desc='Player1',
        team_index=0,
        category=1,
    )
    p2 = GameEntity(
        game_id='sm5_base_missile',
        entity_id='P2',
        type='player',
        desc='Player2',
        team_index=1,
        category=2,
    )
    base = GameEntity(
        game_id='sm5_base_missile',
        entity_id='B1',
        type='base',
        desc='Earth Base',
        team_index=1,
    )
    game.entities = [p1, p2, base]
    game.teams = [
        GameTeam(
            game_id='sm5_base_missile',
            team_index=0,
            desc='Fire Team',
            color_enum=11,
            color_desc='Fire',
            color_rgb='#FF5000',
        ),
        GameTeam(
            game_id='sm5_base_missile',
            team_index=1,
            desc='Earth Team',
            color_enum=12,
            color_desc='Earth',
            color_rgb='#00FF00',
        ),
    ]
    game.events = [
        GameEvent(
            time=1000,
            event_type=SM5_EVENT_MISSILE_BASE_DAMAGE,
            actor_entity_id='P1',
            target_entity_id='B1',
        ),
        GameEvent(
            time=2000,
            event_type=SM5_EVENT_MISSILE_BASE_DAMAGE,
            actor_entity_id='P2',
            target_entity_id='B1',
        ),
        GameEvent(
            time=3000,
            event_type=SM5_EVENT_MISSILE_BASE_DESTROY,
            actor_entity_id='P1',
            target_entity_id='B1',
        ),
        GameEvent(
            time=4000,
            event_type=SM5_EVENT_LOCKING,
            actor_entity_id='P1',
            target_entity_id='B1',
        ),
        GameEvent(
            time=5000,
            event_type=SM5_EVENT_MISSILE_BASE_DESTROY,
            actor_entity_id='P1',
            target_entity_id='B1',
        ),
    ]

    hud_gen = VisualElementGenerator(game=game, player_name='Player1')
    assert len(hud_gen.player_event_log) == 3
    assert hud_gen.player_event_log[0].desc == 'Missiled base Earth Base'
    assert hud_gen.player_event_log[0].time == 1000
    assert hud_gen.player_event_log[0].event_type == '0302'

    assert hud_gen.player_event_log[1].desc == 'Missiled base Earth Base'
    assert hud_gen.player_event_log[1].time == 3000
    assert hud_gen.player_event_log[1].event_type == '0303'

    assert hud_gen.player_event_log[2].desc == 'Locking Earth Base'
    assert hud_gen.player_event_log[2].time == 4000
    assert (
        hud_gen.player_event_log[2].follow_up_desc == 'Missiled base Earth Base'
    )
    assert hud_gen.player_event_log[2].follow_up_time == 5000


def test_player_events_base_rendering() -> None:
    game = LFGame(
        game_id='sm5_base_render',
        game_type='SM5',
        duration=60000,
    )
    p1 = GameEntity(
        game_id='sm5_base_render',
        entity_id='P1',
        type='player',
        desc='Player1',
        team_index=0,
        category=1,
    )
    base = GameEntity(
        game_id='sm5_base_render',
        entity_id='B1',
        type='base',
        desc='Earth Base',
        team_index=1,
    )
    game.entities = [p1, base]
    game.teams = [
        GameTeam(
            game_id='sm5_base_render',
            team_index=0,
            desc='Fire Team',
            color_enum=11,
            color_desc='Fire',
            color_rgb='#FF5000',
        ),
        GameTeam(
            game_id='sm5_base_render',
            team_index=1,
            desc='Earth Team',
            color_enum=12,
            color_desc='Earth',
            color_rgb='#00FF00',
        ),
    ]
    game.events = [
        GameEvent(
            time=1000,
            event_type=SM5_EVENT_HIT_BASE,
            actor_entity_id='P1',
            target_entity_id='B1',
        ),
        GameEvent(
            time=5000,
            event_type=SM5_EVENT_DESTROY_BASE,
            actor_entity_id='P1',
            target_entity_id='B1',
        ),
    ]
    hud_gen = VisualElementGenerator(game=game, player_name='Player1')
    elements_at_2000 = hud_gen.generate_at(2000)
    pe_at_2000 = [el for el in elements_at_2000 if el.element_type == 'text']
    assert any(el.text == 'Zapped base Earth Base' for el in pe_at_2000)

    elements_at_6000 = hud_gen.generate_at(6000)
    pe_at_6000 = [el for el in elements_at_6000 if el.element_type == 'text']
    assert any(el.text == 'Destroyed base Earth Base' for el in pe_at_6000)


def test_player_name_element_team_color() -> None:
    game = LFGame(
        game_id='sm5_name_color',
        game_type='SM5',
        duration=60000,
    )
    p1 = GameEntity(
        game_id='sm5_name_color',
        entity_id='P1',
        type='player',
        desc='RedPlayer',
        team_index=0,
        category=1,
    )
    p2 = GameEntity(
        game_id='sm5_name_color',
        entity_id='P2',
        type='player',
        desc='BluePlayer',
        team_index=1,
        category=1,
    )
    game.entities = [p1, p2]
    game.teams = [
        GameTeam(
            game_id='sm5_name_color',
            team_index=0,
            desc='Red Team',
            color_enum=0,
            color_desc='Red',
            color_rgb='#FF0000',
        ),
        GameTeam(
            game_id='sm5_name_color',
            team_index=1,
            desc='Blue Team',
            color_enum=1,
            color_desc='Blue',
            color_rgb='#0000FF',
        ),
    ]

    hud_gen = VisualElementGenerator(game=game, player_name='RedPlayer')
    elements = hud_gen.generate_at(1000)

    name_el = next((el for el in elements if el.text == 'RedPlayer'), None)
    assert name_el is not None
    assert name_el.player_to_color is not None
    assert name_el.player_to_color.get('RedPlayer') == '#FF0000'

    # Verify when player_events_in_color is False, player_to_color is None
    config_disabled = {'player_events_in_color': False}
    hud_gen_disabled = VisualElementGenerator(
        game=game, player_name='RedPlayer', config=config_disabled
    )
    elements_disabled = hud_gen_disabled.generate_at(1000)
    name_el_disabled = next(
        (el for el in elements_disabled if el.text == 'RedPlayer'), None
    )
    assert name_el_disabled is not None
    assert name_el_disabled.player_to_color is None


def _create_test_laserball_game() -> LFGame:
    game = LFGame(
        game_id='test_lb_game',
        timestamp=datetime.now(),
        game_type='Laserball',
        normalized_game_type='Laserball',
    )
    t1 = GameTeam(
        game_id='test_lb_game',
        team_index=0,
        desc='Red Team',
        color_enum=0,
        color_desc='Red',
        color_rgb='#FF0000',
    )
    t2 = GameTeam(
        game_id='test_lb_game',
        team_index=1,
        desc='Blue Team',
        color_enum=1,
        color_desc='Blue',
        color_rgb='#0000FF',
    )
    game.teams = [t1, t2]

    p1 = GameEntity(
        game_id='test_lb_game',
        entity_id='P1',
        type='player',
        desc='RedStriker',
        team_index=0,
        level=1,
        category=1,
        battlesuit='Suit1',
    )
    p2 = GameEntity(
        game_id='test_lb_game',
        entity_id='P2',
        type='player',
        desc='BlueStriker',
        team_index=1,
        level=1,
        category=1,
        battlesuit='Suit2',
    )
    game.entities = [p1, p2]

    game.events = [
        GameEvent(
            game_id='test_lb_game',
            time=5000,
            event_type=LASERBALL_EVENT_GOAL,
            actor_entity_id='P1',
            action='goal',
            raw_message='',
        ),
        GameEvent(
            game_id='test_lb_game',
            time=8000,
            event_type=LASERBALL_EVENT_GOAL,
            actor_entity_id='P2',
            action='goal',
            raw_message='',
        ),
        GameEvent(
            game_id='test_lb_game',
            time=11000,
            event_type=LASERBALL_EVENT_GOAL,
            actor_entity_id='P2',
            action='goal',
            raw_message='',
        ),
    ]
    return game


def test_laserball_team_scores_element_generated() -> None:
    game = _create_test_laserball_game()
    hud_gen = VisualElementGenerator(game=game, player_name='RedStriker')

    # Before any goals (time=1000)
    elements = hud_gen.generate_at(1000)
    team_scores_el = next((el for el in elements if el.text == '0 : 0'), None)
    assert team_scores_el is not None
    assert team_scores_el.element_type == 'text'
    assert team_scores_el.x == 0.02
    assert team_scores_el.y == 0.2
    assert team_scores_el.align == 'left'
    assert team_scores_el.style.size == 64
    assert team_scores_el.text_segments == [
        ('0', '#FF0000'),
        (' : ', None),
        ('0', '#0000FF'),
    ]
    assert hud_gen.current_variables['team_scores'] == '0 : 0'

    # After P1 scores (time=6000)
    elements_6s = hud_gen.generate_at(6000)
    team_scores_6s = next(
        (el for el in elements_6s if el.text == '1 : 0'), None
    )
    assert team_scores_6s is not None
    assert team_scores_6s.text_segments == [
        ('1', '#FF0000'),
        (' : ', None),
        ('0', '#0000FF'),
    ]
    assert hud_gen.current_variables['team_scores'] == '1 : 0'

    # After P2 scores twice (time=12000)
    elements_12s = hud_gen.generate_at(12000)
    team_scores_12s = next(
        (el for el in elements_12s if el.text == '1 : 2'), None
    )
    assert team_scores_12s is not None
    assert team_scores_12s.text_segments == [
        ('1', '#FF0000'),
        (' : ', None),
        ('2', '#0000FF'),
    ]
    assert hud_gen.current_variables['team_scores'] == '1 : 2'


def test_laserball_team_scores_disabled_in_config() -> None:
    game = _create_test_laserball_game()
    config = {'elements': {'team_scores': {'enabled': False}}}
    hud_gen = VisualElementGenerator(
        game=game, player_name='RedStriker', config=config
    )
    elements = hud_gen.generate_at(1000)
    team_scores_el = next((el for el in elements if el.text == '0 : 0'), None)
    assert team_scores_el is None


def test_team_scores_not_generated_for_sm5() -> None:
    game = LFGame(
        game_id='sm5_no_scores',
        timestamp=datetime.now(),
        game_type='SM5',
        normalized_game_type='Space Marines 5',
    )
    game.teams = [
        GameTeam(
            game_id='sm5_no_scores',
            team_index=0,
            desc='Red',
            color_enum=0,
            color_desc='Red',
            color_rgb='#FF0000',
        ),
        GameTeam(
            game_id='sm5_no_scores',
            team_index=1,
            desc='Blue',
            color_enum=1,
            color_desc='Blue',
            color_rgb='#0000FF',
        ),
    ]
    game.entities = [
        GameEntity(
            game_id='sm5_no_scores',
            entity_id='P1',
            type='player',
            desc='Player1',
            team_index=0,
            level=1,
            category=1,
            battlesuit='Suit1',
        )
    ]
    game.events = []
    hud_gen = VisualElementGenerator(game=game, player_name='Player1')
    elements = hud_gen.generate_at(1000)
    team_scores_el = next(
        (el for el in elements if el.text and ' : ' in el.text), None
    )
    assert team_scores_el is None
    assert hud_gen.current_variables['team_scores'] == ''


def test_laserball_team_scores_custom_formatting_and_position() -> None:
    game = _create_test_laserball_game()
    config = {
        'elements': {
            'team_scores': {
                'x': 0.45,
                'y': 0.08,
                'align': 'left',
                'style': {'size': 48},
                'formatted_text': 'Score: {{ team_scores }} FT',
            }
        }
    }
    hud_gen = VisualElementGenerator(
        game=game, player_name='RedStriker', config=config
    )
    elements = hud_gen.generate_at(6000)
    team_scores_el = next(
        (el for el in elements if 'Score: 1 : 0 FT' in (el.text or '')), None
    )
    assert team_scores_el is not None
    assert team_scores_el.x == 0.45
    assert team_scores_el.y == 0.08
    assert team_scores_el.align == 'left'
    assert team_scores_el.style.size == 48
    assert team_scores_el.text_segments == [
        ('Score: ', None),
        ('1', '#FF0000'),
        (' : ', None),
        ('0', '#0000FF'),
        (' FT', None),
    ]


def _create_test_laserball_ball_game() -> LFGame:
    game = LFGame(
        game_id='test_lb_ball_game',
        timestamp=datetime.now(timezone.utc),
        game_type='Laserball',
        normalized_game_type='Laserball',
    )
    t1 = GameTeam(
        game_id='test_lb_ball_game',
        team_index=0,
        desc='Red Team',
        color_enum=0,
        color_desc='Red',
        color_rgb='#FF0000',
    )
    t2 = GameTeam(
        game_id='test_lb_ball_game',
        team_index=1,
        desc='Blue Team',
        color_enum=1,
        color_desc='Blue',
        color_rgb='#0000FF',
    )
    game.teams = [t1, t2]

    p1 = GameEntity(
        game_id='test_lb_ball_game',
        entity_id='P1',
        type='player',
        desc='RedStriker',
        team_index=0,
        level=1,
        category=1,
        battlesuit='Suit1',
    )
    p2 = GameEntity(
        game_id='test_lb_ball_game',
        entity_id='P2',
        type='player',
        desc='BlueStriker',
        team_index=1,
        level=1,
        category=1,
        battlesuit='Suit2',
    )
    game.entities = [p1, p2]

    game.events = [
        GameEvent(
            game_id='test_lb_ball_game',
            time=2000,
            event_type=LASERBALL_EVENT_GETS_BALL,
            actor_entity_id='P1',
            action='gets_ball',
            raw_message='',
        ),
        GameEvent(
            game_id='test_lb_ball_game',
            time=6000,
            event_type=LASERBALL_EVENT_PASS,
            actor_entity_id='P1',
            target_entity_id='P2',
            action='pass',
            raw_message='',
        ),
        GameEvent(
            game_id='test_lb_ball_game',
            time=10000,
            event_type=LASERBALL_EVENT_GOAL,
            actor_entity_id='P2',
            action='goal',
            raw_message='',
        ),
    ]
    return game


def test_laserball_ball_carrier_element_generated() -> None:
    game = _create_test_laserball_ball_game()
    hud_gen = VisualElementGenerator(game=game, player_name='RedStriker')

    # Before ball is picked up (time=1000)
    elements_1s = hud_gen.generate_at(1000)
    carrier_el_1s = next(
        (el for el in elements_1s if '[img:ball.png]' in (el.text or '')), None
    )
    assert carrier_el_1s is None
    assert hud_gen.current_variables['ball_carrier'] == ''

    # While P1 holds ball (time=4000)
    elements_4s = hud_gen.generate_at(4000)
    carrier_el_4s = next(
        (el for el in elements_4s if el.text == '[img:ball.png] RedStriker'),
        None,
    )
    assert carrier_el_4s is not None
    assert carrier_el_4s.element_type == 'text'
    assert carrier_el_4s.x == 0.16
    assert carrier_el_4s.y == 0.23
    assert carrier_el_4s.align == 'left'
    assert carrier_el_4s.style.size == 24
    assert carrier_el_4s.text_segments == [
        ('[img:ball.png] ', None),
        ('RedStriker', '#FF0000'),
    ]
    assert hud_gen.current_variables['ball_carrier'] == 'RedStriker'
    assert hud_gen.current_variables['ball_carrier_team'] == 'Red Team'
    assert hud_gen.current_variables['ball_carrier_team_color'] == '#FF0000'

    # While P2 holds ball after pass (time=8000)
    elements_8s = hud_gen.generate_at(8000)
    carrier_el_8s = next(
        (el for el in elements_8s if el.text == '[img:ball.png] BlueStriker'),
        None,
    )
    assert carrier_el_8s is not None
    assert carrier_el_8s.text_segments == [
        ('[img:ball.png] ', None),
        ('BlueStriker', '#0000FF'),
    ]
    assert hud_gen.current_variables['ball_carrier'] == 'BlueStriker'

    # After P2 scores goal (time=12000, nobody has ball)
    elements_12s = hud_gen.generate_at(12000)
    carrier_el_12s = next(
        (el for el in elements_12s if '[img:ball.png]' in (el.text or '')), None
    )
    assert carrier_el_12s is None
    assert hud_gen.current_variables['ball_carrier'] == ''


def test_laserball_ball_carrier_disabled_in_config() -> None:
    game = _create_test_laserball_ball_game()
    config = {'elements': {'ball_carrier': {'enabled': False}}}
    hud_gen = VisualElementGenerator(
        game=game, player_name='RedStriker', config=config
    )
    elements = hud_gen.generate_at(4000)
    carrier_el = next(
        (
            el
            for el in elements
            if '[img:ball.png]' in (el.text or '')
            and 'RedStriker' in (el.text or '')
        ),
        None,
    )
    assert carrier_el is None


def test_laserball_ball_carrier_custom_formatting_and_position() -> None:
    game = _create_test_laserball_ball_game()
    config = {
        'elements': {
            'ball_carrier': {
                'x': 0.15,
                'y': 0.25,
                'align': 'left',
                'style': {'size': 30},
                'formatted_text': 'Carrier: {{ ball_carrier }}',
            }
        }
    }
    hud_gen = VisualElementGenerator(
        game=game, player_name='RedStriker', config=config
    )
    elements = hud_gen.generate_at(4000)
    carrier_el = next(
        (
            el
            for el in elements
            if 'Carrier: [img:ball.png] RedStriker' in (el.text or '')
        ),
        None,
    )
    assert carrier_el is not None
    assert carrier_el.x == 0.15
    assert carrier_el.y == 0.25
    assert carrier_el.align == 'left'
    assert carrier_el.style.size == 30
    assert carrier_el.text_segments == [
        ('Carrier: ', None),
        ('[img:ball.png] ', None),
        ('RedStriker', '#FF0000'),
    ]


def test_laserball_ball_indicator_flashing() -> None:
    game = _create_test_laserball_ball_game()
    hud_gen = VisualElementGenerator(game=game, player_name='RedStriker')

    # Before ball is picked up (time=1000, even though odd/even, no ball)
    elements_1s = hud_gen.generate_at(1000)
    indicator_1s = next(
        (el for el in elements_1s if el.text == '[img:ball.png]'), None
    )
    assert indicator_1s is None
    assert hud_gen.current_variables['has_ball'] == 'False'
    assert hud_gen.current_variables['ball_indicator'] == ''
    assert hud_gen.current_variables['ball_indicator_2'] == ''

    # P1 has ball: time=2000 (toggle cycle 6, even: ball_indicator peak)
    # Starts with left at 1.0 and right at 0.0 (combined opacity 1.0)
    elements_2s = hud_gen.generate_at(2000)
    indicator_left_2s = next(
        (
            el
            for el in elements_2s
            if el.formatted_text == '{{ ball_indicator }}'
        ),
        None,
    )
    indicator_right_2s = next(
        (
            el
            for el in elements_2s
            if el.formatted_text == '{{ ball_indicator_2 }}'
        ),
        None,
    )
    assert indicator_left_2s is not None
    assert indicator_right_2s is not None
    assert indicator_left_2s.element_type == 'text'
    assert indicator_left_2s.x == 0.35
    assert indicator_left_2s.y == 0.025
    assert indicator_left_2s.align == 'center'
    assert indicator_left_2s.style.size == 72
    assert indicator_left_2s.alpha == 1.0
    assert indicator_right_2s.alpha == 0.0
    assert indicator_left_2s.alpha + indicator_right_2s.alpha == 1.0
    assert hud_gen.current_variables['has_ball'] == 'True'
    assert hud_gen.current_variables['ball_indicator'] == '[img:ball.png]'
    assert hud_gen.current_variables['ball_indicator_2'] == '[img:ball.png]'

    # Midpoint of first toggle (~2167 ms): both indicators at ~0.5
    elements_2_mid = hud_gen.generate_at(2167)
    ind_left_mid = next(
        (
            el
            for el in elements_2_mid
            if el.formatted_text == '{{ ball_indicator }}'
        ),
        None,
    )
    ind_right_mid = next(
        (
            el
            for el in elements_2_mid
            if el.formatted_text == '{{ ball_indicator_2 }}'
        ),
        None,
    )
    assert ind_left_mid is not None
    assert ind_right_mid is not None
    assert round(ind_left_mid.alpha, 2) == 0.50
    assert round(ind_right_mid.alpha, 2) == 0.50
    assert round(ind_left_mid.alpha + ind_right_mid.alpha, 6) == 1.0

    # Second toggle cycle (~2334 ms, odd cycle 7): right at ~1.0, left at ~0.0
    elements_c2 = hud_gen.generate_at(2334)
    ind_left_c2 = next(
        (
            el
            for el in elements_c2
            if el.formatted_text == '{{ ball_indicator }}'
        ),
        None,
    )
    ind_right_c2 = next(
        (
            el
            for el in elements_c2
            if el.formatted_text == '{{ ball_indicator_2 }}'
        ),
        None,
    )
    assert ind_left_c2 is not None
    assert ind_right_c2 is not None
    assert ind_right_c2.alpha > 0.99
    assert ind_left_c2.alpha < 0.01
    assert round(ind_left_c2.alpha + ind_right_c2.alpha, 6) == 1.0

    # Midpoint of second toggle (~2500 ms): both indicators at 0.5
    elements_c2_mid = hud_gen.generate_at(2500)
    ind_left_c2_mid = next(
        (
            el
            for el in elements_c2_mid
            if el.formatted_text == '{{ ball_indicator }}'
        ),
        None,
    )
    ind_right_c2_mid = next(
        (
            el
            for el in elements_c2_mid
            if el.formatted_text == '{{ ball_indicator_2 }}'
        ),
        None,
    )
    assert ind_left_c2_mid is not None
    assert ind_right_c2_mid is not None
    assert round(ind_left_c2_mid.alpha, 4) == 0.5
    assert round(ind_right_c2_mid.alpha, 4) == 0.5
    assert round(ind_left_c2_mid.alpha + ind_right_c2_mid.alpha, 6) == 1.0

    # Third toggle cycle (~2667 ms, even cycle 8): left back at ~1.0, right ~0.0
    elements_c3 = hud_gen.generate_at(2667)
    ind_left_c3 = next(
        (
            el
            for el in elements_c3
            if el.formatted_text == '{{ ball_indicator }}'
        ),
        None,
    )
    ind_right_c3 = next(
        (
            el
            for el in elements_c3
            if el.formatted_text == '{{ ball_indicator_2 }}'
        ),
        None,
    )
    assert ind_left_c3 is not None
    assert ind_right_c3 is not None
    assert ind_left_c3.alpha > 0.99
    assert ind_right_c3.alpha < 0.01
    assert round(ind_left_c3.alpha + ind_right_c3.alpha, 6) == 1.0

    # Fourth toggle cycle (time=3000 ms, odd cycle 9: ball_indicator_2 at 1.0)
    elements_3s = hud_gen.generate_at(3000)
    ind_left_3s = next(
        (
            el
            for el in elements_3s
            if el.formatted_text == '{{ ball_indicator }}'
        ),
        None,
    )
    indicator2_3s = next(
        (
            el
            for el in elements_3s
            if el.formatted_text == '{{ ball_indicator_2 }}'
        ),
        None,
    )
    assert ind_left_3s is not None
    assert indicator2_3s is not None
    assert indicator2_3s.element_type == 'text'
    assert indicator2_3s.x == 0.65
    assert indicator2_3s.y == 0.025
    assert indicator2_3s.align == 'center'
    assert indicator2_3s.style.size == 72
    assert ind_left_3s.alpha == 0.0
    assert indicator2_3s.alpha == 1.0
    assert round(ind_left_3s.alpha + indicator2_3s.alpha, 6) == 1.0

    # Midpoint of fourth toggle (~3167 ms): both indicators at ~0.5
    elements_3_mid = hud_gen.generate_at(3167)
    ind_left_3_mid = next(
        (
            el
            for el in elements_3_mid
            if el.formatted_text == '{{ ball_indicator }}'
        ),
        None,
    )
    indicator2_3_mid = next(
        (
            el
            for el in elements_3_mid
            if el.formatted_text == '{{ ball_indicator_2 }}'
        ),
        None,
    )
    assert ind_left_3_mid is not None
    assert indicator2_3_mid is not None
    assert round(ind_left_3_mid.alpha, 2) == 0.50
    assert round(indicator2_3_mid.alpha, 2) == 0.50
    assert round(ind_left_3_mid.alpha + indicator2_3_mid.alpha, 6) == 1.0

    # P1 has ball: time=4000 (even cycle 12: ball_indicator at 1.0)
    elements_4s = hud_gen.generate_at(4000)
    ind_left_4s = next(
        (
            el
            for el in elements_4s
            if el.formatted_text == '{{ ball_indicator }}'
        ),
        None,
    )
    ind_right_4s = next(
        (
            el
            for el in elements_4s
            if el.formatted_text == '{{ ball_indicator_2 }}'
        ),
        None,
    )
    assert ind_left_4s is not None
    assert ind_right_4s is not None
    assert ind_left_4s.alpha == 1.0
    assert ind_right_4s.alpha == 0.0
    assert ind_left_4s.alpha + ind_right_4s.alpha == 1.0

    # P1 has ball: time=5000 (odd cycle 15: ball_indicator_2 at 1.0)
    elements_5s = hud_gen.generate_at(5000)
    ind_left_5s = next(
        (
            el
            for el in elements_5s
            if el.formatted_text == '{{ ball_indicator }}'
        ),
        None,
    )
    ind_right_5s = next(
        (
            el
            for el in elements_5s
            if el.formatted_text == '{{ ball_indicator_2 }}'
        ),
        None,
    )
    assert ind_left_5s is not None
    assert ind_right_5s is not None
    assert ind_left_5s.alpha == 0.0
    assert ind_right_5s.alpha == 1.0
    assert ind_left_5s.alpha + ind_right_5s.alpha == 1.0

    # After P1 passes ball to P2 (time=8000, focus player P1 has no ball)
    elements_8s = hud_gen.generate_at(8000)
    assert not any(
        el.formatted_text in ('{{ ball_indicator }}', '{{ ball_indicator_2 }}')
        for el in elements_8s
    )
    assert hud_gen.current_variables['has_ball'] == 'False'
    assert hud_gen.current_variables['ball_indicator'] == ''
    assert hud_gen.current_variables['ball_indicator_2'] == ''


def test_laserball_ball_indicator_configurable_speed() -> None:
    game = _create_test_laserball_ball_game()

    # Test baseline speed = 1.0 (1 toggle per second)
    config_1x = {'elements': {'ball_indicator': {'speed': 1.0}}}
    hud_1x = VisualElementGenerator(
        game=game, player_name='RedStriker', config=config_1x
    )
    # At 2000 ms: ball_indicator starts at 1.0, ball_indicator_2 at 0.0
    el_2000 = hud_1x.generate_at(2000)
    b_2000 = next(
        (el for el in el_2000 if el.formatted_text == '{{ ball_indicator }}'),
        None,
    )
    b2_2000 = next(
        (el for el in el_2000 if el.formatted_text == '{{ ball_indicator_2 }}'),
        None,
    )
    assert b_2000 is not None
    assert b2_2000 is not None
    assert b_2000.alpha == 1.0
    assert b2_2000.alpha == 0.0
    assert b_2000.alpha + b2_2000.alpha == 1.0

    # At 2500 ms: midpoint, both at 0.5
    el_2500 = hud_1x.generate_at(2500)
    b_2500 = next(
        (el for el in el_2500 if el.formatted_text == '{{ ball_indicator }}'),
        None,
    )
    b2_2500 = next(
        (el for el in el_2500 if el.formatted_text == '{{ ball_indicator_2 }}'),
        None,
    )
    assert b_2500 is not None
    assert b2_2500 is not None
    assert round(b_2500.alpha, 4) == 0.5
    assert round(b2_2500.alpha, 4) == 0.5
    assert round(b_2500.alpha + b2_2500.alpha, 6) == 1.0

    # At 3000 ms: toggles to ball_indicator_2 (1 second per toggle)
    el_3000 = hud_1x.generate_at(3000)
    b_3000 = next(
        (el for el in el_3000 if el.formatted_text == '{{ ball_indicator }}'),
        None,
    )
    b2_3000 = next(
        (el for el in el_3000 if el.formatted_text == '{{ ball_indicator_2 }}'),
        None,
    )
    assert b_3000 is not None
    assert b2_3000 is not None
    assert b_3000.alpha == 0.0
    assert b2_3000.alpha == 1.0
    assert b_3000.alpha + b2_3000.alpha == 1.0

    # At 3500 ms: odd cycle midpoint, both at 0.5
    el_3500 = hud_1x.generate_at(3500)
    b_3500 = next(
        (el for el in el_3500 if el.formatted_text == '{{ ball_indicator }}'),
        None,
    )
    b2_3500 = next(
        (el for el in el_3500 if el.formatted_text == '{{ ball_indicator_2 }}'),
        None,
    )
    assert b_3500 is not None
    assert b2_3500 is not None
    assert round(b_3500.alpha, 4) == 0.5
    assert round(b2_3500.alpha, 4) == 0.5
    assert round(b_3500.alpha + b2_3500.alpha, 6) == 1.0

    # Test speed = 6.0 (toggle every 166.67 ms) via top-level ball_indicator_speed
    config_6x = {'ball_indicator_speed': 6.0}
    hud_6x = VisualElementGenerator(
        game=game, player_name='RedStriker', config=config_6x
    )
    # At 2000 ms: cycle_idx = int(2000 * 6 / 1000) = 12 (ball_indicator at 1.0)
    el_6x_start = hud_6x.generate_at(2000)
    b_6x_start = next(
        (
            el
            for el in el_6x_start
            if el.formatted_text == '{{ ball_indicator }}'
        ),
        None,
    )
    b2_6x_start = next(
        (
            el
            for el in el_6x_start
            if el.formatted_text == '{{ ball_indicator_2 }}'
        ),
        None,
    )
    assert b_6x_start is not None
    assert b2_6x_start is not None
    assert b_6x_start.alpha == 1.0
    assert b2_6x_start.alpha == 0.0

    # At 2083 ms: midpoint of first toggle (~83.3 ms in) -> both at ~0.5
    el_6x_mid = hud_6x.generate_at(2083)
    b_6x_mid = next(
        (el for el in el_6x_mid if el.formatted_text == '{{ ball_indicator }}'),
        None,
    )
    b2_6x_mid = next(
        (
            el
            for el in el_6x_mid
            if el.formatted_text == '{{ ball_indicator_2 }}'
        ),
        None,
    )
    assert b_6x_mid is not None
    assert b2_6x_mid is not None
    assert round(b_6x_mid.alpha, 2) == 0.50
    assert round(b2_6x_mid.alpha, 2) == 0.50
    assert round(b_6x_mid.alpha + b2_6x_mid.alpha, 6) == 1.0

    # At 2167 ms: cycle_idx = int(2167 * 6 / 1000) = 13 (ball_indicator_2 ~1.0)
    el_6x_c2 = hud_6x.generate_at(2167)
    b_6x_c2 = next(
        (el for el in el_6x_c2 if el.formatted_text == '{{ ball_indicator }}'),
        None,
    )
    b2_6x_c2 = next(
        (
            el
            for el in el_6x_c2
            if el.formatted_text == '{{ ball_indicator_2 }}'
        ),
        None,
    )
    assert b_6x_c2 is not None
    assert b2_6x_c2 is not None
    assert b2_6x_c2.alpha > 0.99
    assert b_6x_c2.alpha < 0.01
    assert round(b_6x_c2.alpha + b2_6x_c2.alpha, 6) == 1.0


def test_laserball_ball_indicator_combined_opacity_and_example() -> None:
    game = _create_test_laserball_ball_game()
    config = {'elements': {'ball_indicator': {'speed': 1.0}}}
    hud_gen = VisualElementGenerator(
        game=game, player_name='RedStriker', config=config
    )

    # At 2700 ms: 70% into the even toggle (2000-3000ms interval).
    # Left indicator should be 0.3, right indicator should be 0.7.
    elements_2700 = hud_gen.generate_at(2700)
    ind_left = next(
        (
            el
            for el in elements_2700
            if el.formatted_text == '{{ ball_indicator }}'
        ),
        None,
    )
    ind_right = next(
        (
            el
            for el in elements_2700
            if el.formatted_text == '{{ ball_indicator_2 }}'
        ),
        None,
    )
    assert ind_left is not None
    assert ind_right is not None
    assert round(ind_left.alpha, 4) == 0.3
    assert round(ind_right.alpha, 4) == 0.7
    assert round(ind_left.alpha + ind_right.alpha, 6) == 1.0

    # At 2300 ms: 30% into the even toggle.
    # Left indicator should be 0.7, right indicator should be 0.3.
    elements_2300 = hud_gen.generate_at(2300)
    ind_left_2300 = next(
        (
            el
            for el in elements_2300
            if el.formatted_text == '{{ ball_indicator }}'
        ),
        None,
    )
    ind_right_2300 = next(
        (
            el
            for el in elements_2300
            if el.formatted_text == '{{ ball_indicator_2 }}'
        ),
        None,
    )
    assert ind_left_2300 is not None
    assert ind_right_2300 is not None
    assert round(ind_left_2300.alpha, 4) == 0.7
    assert round(ind_right_2300.alpha, 4) == 0.3
    assert round(ind_left_2300.alpha + ind_right_2300.alpha, 6) == 1.0

    # Test configuring speed via ball_indicator_2 element
    config_b2 = {'elements': {'ball_indicator_2': {'speed': 2.5}}}
    hud_b2 = VisualElementGenerator(
        game=game, player_name='RedStriker', config=config_b2
    )
    assert hud_b2._get_ball_indicator_speed() == 2.5

    # Test configuring speed via style.speed
    config_style = {'elements': {'ball_indicator': {'style': {'speed': 4.5}}}}
    hud_style = VisualElementGenerator(
        game=game, player_name='RedStriker', config=config_style
    )
    assert hud_style._get_ball_indicator_speed() == 4.5

    # Test configuring speed via general speed key
    config_general = {'speed': 5.0}
    hud_general = VisualElementGenerator(
        game=game, player_name='RedStriker', config=config_general
    )
    assert hud_general._get_ball_indicator_speed() == 5.0


def test_laserball_ball_indicator_disabled_in_config() -> None:
    game = _create_test_laserball_ball_game()
    config = {'elements': {'ball_indicator': {'enabled': False}}}
    hud_gen = VisualElementGenerator(
        game=game, player_name='RedStriker', config=config
    )
    elements = hud_gen.generate_at(2000)
    indicator = next(
        (el for el in elements if el.formatted_text == '{{ ball_indicator }}'),
        None,
    )
    assert indicator is None


def test_laserball_ball_indicator_2_disabled_in_config() -> None:
    game = _create_test_laserball_ball_game()
    config = {'elements': {'ball_indicator_2': {'enabled': False}}}
    hud_gen = VisualElementGenerator(
        game=game, player_name='RedStriker', config=config
    )
    elements = hud_gen.generate_at(3000)
    indicator = next(
        (
            el
            for el in elements
            if el.formatted_text == '{{ ball_indicator_2 }}'
        ),
        None,
    )
    assert indicator is None


def test_laserball_ball_elements_not_generated_for_sm5() -> None:
    game = LFGame(
        game_id='sm5_no_ball',
        timestamp=datetime.now(timezone.utc),
        game_type='SM5',
        normalized_game_type='Space Marines 5',
    )
    game.teams = [
        GameTeam(
            game_id='sm5_no_ball',
            team_index=0,
            desc='Red',
            color_enum=0,
            color_desc='Red',
            color_rgb='#FF0000',
        ),
    ]
    game.entities = [
        GameEntity(
            game_id='sm5_no_ball',
            entity_id='P1',
            type='player',
            desc='Player1',
            team_index=0,
            level=1,
            category=1,
            battlesuit='Suit1',
        )
    ]
    game.events = []
    hud_gen = VisualElementGenerator(game=game, player_name='Player1')
    elements = hud_gen.generate_at(2000)
    ball_el = next(
        (el for el in elements if '[img:ball.png]' in (el.text or '')), None
    )
    assert ball_el is None
    assert hud_gen.current_variables['ball_carrier'] == ''
    assert hud_gen.current_variables['ball_indicator'] == ''
    assert hud_gen.current_variables['has_ball'] == 'False'


def test_laserball_player_score_not_shown() -> None:
    game = _create_test_laserball_ball_game()
    hud_gen = VisualElementGenerator(game=game, player_name='RedStriker')
    elements = hud_gen.generate_at(4000)
    score_el = next(
        (el for el in elements if el.formatted_text == '{{ player_score }}'),
        None,
    )
    assert score_el is None


def test_laserball_block_and_steal_hit_borders() -> None:
    game = LFGame(
        game_id='test_lb_block_steal',
        timestamp=datetime.now(timezone.utc),
        game_type='Laserball',
        normalized_game_type='Laserball',
    )
    t1 = GameTeam(
        game_id='test_lb_block_steal',
        team_index=0,
        desc='Red',
        color_enum=0,
        color_desc='Red',
        color_rgb='#FF0000',
    )
    t2 = GameTeam(
        game_id='test_lb_block_steal',
        team_index=1,
        desc='Blue',
        color_enum=1,
        color_desc='Blue',
        color_rgb='#0000FF',
    )
    game.teams = [t1, t2]
    p1 = GameEntity(
        game_id='test_lb_block_steal',
        entity_id='P1',
        type='player',
        desc='RedCarrier',
        team_index=0,
        level=1,
        category=1,
        battlesuit='Suit1',
    )
    p2 = GameEntity(
        game_id='test_lb_block_steal',
        entity_id='P2',
        type='player',
        desc='BlueDefender',
        team_index=1,
        level=1,
        category=1,
        battlesuit='Suit2',
    )
    game.entities = [p1, p2]
    game.events = [
        GameEvent(
            game_id='test_lb_block_steal',
            time=1000,
            event_type=LASERBALL_EVENT_GETS_BALL,
            actor_entity_id='P1',
            action='gets_ball',
            raw_message='',
        ),
        GameEvent(
            game_id='test_lb_block_steal',
            time=3000,
            event_type=LASERBALL_EVENT_STEAL,
            actor_entity_id='P2',
            target_entity_id='P1',
            action='steal',
            raw_message='',
        ),
        GameEvent(
            game_id='test_lb_block_steal',
            time=7000,
            event_type=LASERBALL_EVENT_BLOCK,
            actor_entity_id='P2',
            target_entity_id='P1',
            action='block',
            raw_message='',
        ),
    ]

    hud_gen = VisualElementGenerator(
        game=game,
        player_name='RedCarrier',
        config={'elements': {'hit_border': {'duration_down_s': 1.5}}},
    )
    assert len(hud_gen.hit_borders) == 2

    # Verify steal zap animation on target
    hb_steal = hud_gen.hit_borders[0]
    assert hb_steal.start_ms == 3000
    assert hb_steal.duration_ms == 1500
    assert hb_steal.tint_hex == '#ff0000'

    # Verify block zap animation on target
    hb_block = hud_gen.hit_borders[1]
    assert hb_block.start_ms == 7000
    assert hb_block.duration_ms == 1500
    assert hb_block.tint_hex == '#ff0000'


def test_laserball_player_has_ball_at() -> None:
    game = _create_test_laserball_ball_game()
    hud_gen = VisualElementGenerator(game=game, player_name='RedStriker')

    # Before receiving ball at 2000ms
    assert not hud_gen.player_has_ball_at(0)
    assert not hud_gen.player_has_ball_at(1999)

    # Holding ball between 2000ms and 6000ms (when passed)
    assert hud_gen.player_has_ball_at(2000)
    assert hud_gen.player_has_ball_at(4000)
    assert hud_gen.player_has_ball_at(5999)

    # After passing ball at 6000ms
    assert not hud_gen.player_has_ball_at(6000)
    assert not hud_gen.player_has_ball_at(8000)


def test_player_events_zap_resettable() -> None:
    """Verifies that (Reset) is appended when zapping while resettable."""
    from unittest.mock import MagicMock
    from lfdata.model import LFGame, GameEvent, LFRole
    from lfdata.replay.state import LFReplayPlayerState, LFReplayTeamState
    from lfdata.model.gametypes.sm5_events import (
        SM5_EVENT_DAMAGED_OPPONENT,
        SM5_EVENT_DAMAGED_TEAM,
    )

    game = LFGame(
        game_id='test_zap_resettable_game',
        timestamp=datetime.now(),
        game_type='SM5',
    )
    config = {'show_hit_points_in_events': False}
    gen = VisualElementGenerator(
        game=game,
        player_name='Player1',
        config=config,
    )
    gen.entity_id = 'P1'
    gen.entity_names = {'P1': 'Player1', 'P2': 'Player2', 'P3': 'Player3'}

    mock_replay = MagicMock()
    p1_state = LFReplayPlayerState('P1', LFRole.SCOUT, 0)
    p2_state = LFReplayPlayerState('P2', LFRole.SCOUT, 1)
    p3_state = LFReplayPlayerState('P3', LFRole.SCOUT, 0)
    mock_replay.game_state.players = {
        'P1': p1_state,
        'P2': p2_state,
        'P3': p3_state,
    }
    t0 = LFReplayTeamState(0, 'Fire', '#ff0000')
    t1 = LFReplayTeamState(1, 'Earth', '#00ff00')
    mock_replay.game_state.teams = {0: t0, 1: t1}
    gen.snapshots = [(0, {}, {}), (0, {}, {})]

    # 1. P1 zaps P2 who is in resettable state
    p2_state.resettable_starts_at_ms = 1000
    p2_state.downtime_ends_at_ms = 8000
    ev1 = GameEvent(
        game_id='test_zap_resettable_game',
        time=3000,
        event_type=SM5_EVENT_DAMAGED_OPPONENT,
        actor_entity_id='P1',
        target_entity_id='P2',
    )
    gen._process_hud_event_triggers(
        event=ev1,
        replay=mock_replay,
        desc='',
        resettable_player_ids={'P2'},
    )
    assert len(gen.player_event_log) == 1
    assert gen.player_event_log[0].desc == 'Zapped Player2 (Reset)'

    # 2. P2 zaps P1 while P1 is in resettable state
    p1_state.resettable_starts_at_ms = 1000
    p1_state.downtime_ends_at_ms = 8000
    ev2 = GameEvent(
        game_id='test_zap_resettable_game',
        time=4000,
        event_type=SM5_EVENT_DAMAGED_OPPONENT,
        actor_entity_id='P2',
        target_entity_id='P1',
    )
    gen._process_hud_event_triggers(
        event=ev2,
        replay=mock_replay,
        desc='',
        resettable_player_ids={'P1'},
    )
    assert len(gen.player_event_log) == 2
    assert gen.player_event_log[1].desc == 'Zapped by Player2 (Reset)'

    # 3. P1 zaps P2 when P2 is NOT in resettable state
    ev3 = GameEvent(
        game_id='test_zap_resettable_game',
        time=5000,
        event_type=SM5_EVENT_DAMAGED_OPPONENT,
        actor_entity_id='P1',
        target_entity_id='P2',
    )
    gen._process_hud_event_triggers(
        event=ev3,
        replay=mock_replay,
        desc='',
        resettable_player_ids=set(),
    )
    assert len(gen.player_event_log) == 3
    assert gen.player_event_log[2].desc == 'Zapped Player2'

    # 4. Friendly fire: P1 zaps P3 (teammate) who is in resettable state
    p3_state.resettable_starts_at_ms = 1000
    p3_state.downtime_ends_at_ms = 8000
    ev4 = GameEvent(
        game_id='test_zap_resettable_game',
        time=6000,
        event_type=SM5_EVENT_DAMAGED_TEAM,
        actor_entity_id='P1',
        target_entity_id='P3',
    )
    gen._process_hud_event_triggers(
        event=ev4,
        replay=mock_replay,
        desc='',
        resettable_player_ids={'P3'},
    )
    assert len(gen.player_event_log) == 4
    assert gen.player_event_log[3].desc == 'FRIENDLY zap Player3 (Reset)'

    # 5. Friendly fire: P3 zaps P1 while P1 is in resettable state
    ev5 = GameEvent(
        game_id='test_zap_resettable_game',
        time=7000,
        event_type=SM5_EVENT_DAMAGED_TEAM,
        actor_entity_id='P3',
        target_entity_id='P1',
    )
    gen._process_hud_event_triggers(
        event=ev5,
        replay=mock_replay,
        desc='',
        resettable_player_ids={'P1'},
    )
    assert len(gen.player_event_log) == 5
    assert gen.player_event_log[4].desc == 'FRIENDLY zap by Player3 (Reset)'


def test_player_events_missile_resettable() -> None:
    """Verifies that (Reset) is appended for resettable missile events."""
    from unittest.mock import MagicMock
    from lfdata.model import LFGame, GameEvent, LFRole
    from lfdata.replay.state import LFReplayPlayerState, LFReplayTeamState
    from lfdata.model.gametypes.sm5_events import (
        SM5_EVENT_LOCKING,
        SM5_EVENT_MISSILE_DOWN_OPPONENT,
        SM5_EVENT_MISSILE_DOWN_TEAM,
    )

    game = LFGame(
        game_id='test_missile_resettable_game',
        timestamp=datetime.now(),
        game_type='SM5',
    )
    gen = VisualElementGenerator(game=game, player_name='Player1')
    gen.entity_id = 'P1'
    gen.entity_names = {'P1': 'Player1', 'P2': 'Player2', 'P3': 'Player3'}

    mock_replay = MagicMock()
    p1_state = LFReplayPlayerState('P1', LFRole.HEAVY, 0)
    p2_state = LFReplayPlayerState('P2', LFRole.HEAVY, 1)
    p3_state = LFReplayPlayerState('P3', LFRole.HEAVY, 0)
    mock_replay.game_state.players = {
        'P1': p1_state,
        'P2': p2_state,
        'P3': p3_state,
    }
    t0 = LFReplayTeamState(0, 'Fire', '#ff0000')
    t1 = LFReplayTeamState(1, 'Earth', '#00ff00')
    mock_replay.game_state.teams = {0: t0, 1: t1}
    gen.snapshots = [(0, {}, {}), (0, {}, {})]

    # 1. P1 locks P2, then missiles P2 while P2 is resettable
    ev_lock1 = GameEvent(
        game_id='test_missile_resettable_game',
        time=1000,
        event_type=SM5_EVENT_LOCKING,
        actor_entity_id='P1',
        target_entity_id='P2',
    )
    gen._process_hud_event_triggers(
        event=ev_lock1,
        replay=mock_replay,
        desc='',
    )
    assert len(gen.player_event_log) == 1
    assert gen.player_event_log[0].desc == 'Locking Player2'

    ev_miss1 = GameEvent(
        game_id='test_missile_resettable_game',
        time=3000,
        event_type=SM5_EVENT_MISSILE_DOWN_OPPONENT,
        actor_entity_id='P1',
        target_entity_id='P2',
    )
    gen._process_hud_event_triggers(
        event=ev_miss1,
        replay=mock_replay,
        desc='',
        resettable_player_ids={'P2'},
    )
    assert len(gen.player_event_log) == 1
    assert gen.player_event_log[0].follow_up_desc == 'Missiled Player2 (Reset)'

    # 2. P2 locks P1, then missiles P1 while P1 is resettable
    ev_lock2 = GameEvent(
        game_id='test_missile_resettable_game',
        time=4000,
        event_type=SM5_EVENT_LOCKING,
        actor_entity_id='P2',
        target_entity_id='P1',
    )
    gen._process_hud_event_triggers(
        event=ev_lock2,
        replay=mock_replay,
        desc='',
    )
    assert len(gen.player_event_log) == 2
    assert gen.player_event_log[1].desc == 'Locked by Player2'

    ev_miss2 = GameEvent(
        game_id='test_missile_resettable_game',
        time=6000,
        event_type=SM5_EVENT_MISSILE_DOWN_OPPONENT,
        actor_entity_id='P2',
        target_entity_id='P1',
    )
    gen._process_hud_event_triggers(
        event=ev_miss2,
        replay=mock_replay,
        desc='',
        resettable_player_ids={'P1'},
    )
    assert len(gen.player_event_log) == 2
    assert (
        gen.player_event_log[1].follow_up_desc == 'Missiled by Player2 (Reset)'
    )

    # 3. P1 missiles P2 without lock while P2 is resettable
    ev_miss3 = GameEvent(
        game_id='test_missile_resettable_game',
        time=8000,
        event_type=SM5_EVENT_MISSILE_DOWN_OPPONENT,
        actor_entity_id='P1',
        target_entity_id='P2',
    )
    gen._process_hud_event_triggers(
        event=ev_miss3,
        replay=mock_replay,
        desc='',
        resettable_player_ids={'P2'},
    )
    assert len(gen.player_event_log) == 3
    assert gen.player_event_log[2].desc == 'Missiled Player2 (Reset)'

    # 4. Friendly fire missile: P1 missiles P3 while P3 is resettable
    ev_miss4 = GameEvent(
        game_id='test_missile_resettable_game',
        time=9000,
        event_type=SM5_EVENT_MISSILE_DOWN_TEAM,
        actor_entity_id='P1',
        target_entity_id='P3',
    )
    gen._process_hud_event_triggers(
        event=ev_miss4,
        replay=mock_replay,
        desc='',
        resettable_player_ids={'P3'},
    )
    assert len(gen.player_event_log) == 4
    assert gen.player_event_log[3].desc == 'FRIENDLY missile Player3 (Reset)'


def test_player_events_reset_bundling() -> None:
    """Verifies that reset zaps bundle together and separate from normal."""
    from unittest.mock import MagicMock
    from lfdata.model import LFGame, GameEvent, LFRole
    from lfdata.replay.state import LFReplayPlayerState, LFReplayTeamState
    from lfdata.model.gametypes.sm5_events import SM5_EVENT_DOWNED_OPPONENT

    game = LFGame(
        game_id='test_bundle_reset_game',
        timestamp=datetime.now(),
        game_type='SM5',
    )
    config = {'show_hit_points_in_events': False}
    gen = VisualElementGenerator(
        game=game,
        player_name='Player1',
        config=config,
    )
    gen.entity_id = 'P1'
    gen.entity_names = {'P1': 'Player1', 'P2': 'Player2'}

    mock_replay = MagicMock()
    p1_state = LFReplayPlayerState('P1', LFRole.SCOUT, 0)
    p2_state = LFReplayPlayerState('P2', LFRole.SCOUT, 1)
    mock_replay.game_state.players = {'P1': p1_state, 'P2': p2_state}
    mock_replay.game_state.teams = {
        0: LFReplayTeamState(0, 'Fire', '#ff0000'),
        1: LFReplayTeamState(1, 'Earth', '#00ff00'),
    }
    gen.snapshots = [(0, {}, {}), (0, {}, {})]

    # Normal zap (not resettable)
    ev1 = GameEvent(
        game_id='test_bundle_reset_game',
        time=1000,
        event_type=SM5_EVENT_DOWNED_OPPONENT,
        actor_entity_id='P1',
        target_entity_id='P2',
    )
    gen._process_hud_event_triggers(
        event=ev1,
        replay=mock_replay,
        desc='',
        resettable_player_ids=set(),
    )
    assert len(gen.player_event_log) == 1
    assert gen.player_event_log[0].desc == 'Zapped Player2'

    # Reset zap 1 (resettable) - should NOT bundle with normal zap
    ev2 = GameEvent(
        game_id='test_bundle_reset_game',
        time=5000,
        event_type=SM5_EVENT_DOWNED_OPPONENT,
        actor_entity_id='P1',
        target_entity_id='P2',
    )
    gen._process_hud_event_triggers(
        event=ev2,
        replay=mock_replay,
        desc='',
        resettable_player_ids={'P2'},
    )
    assert len(gen.player_event_log) == 2
    assert gen.player_event_log[1].desc == 'Zapped Player2 (Reset)'

    # Reset zap 2 (resettable) - should bundle with reset zap 1
    ev3 = GameEvent(
        game_id='test_bundle_reset_game',
        time=6000,
        event_type=SM5_EVENT_DOWNED_OPPONENT,
        actor_entity_id='P1',
        target_entity_id='P2',
    )
    gen._process_hud_event_triggers(
        event=ev3,
        replay=mock_replay,
        desc='',
        resettable_player_ids={'P2'},
    )
    assert len(gen.player_event_log) == 2
    assert gen.player_event_log[1].zap_count == 2
    assert (
        gen.player_event_log[1].updates[-1].desc == 'Zapped x2 Player2 (Reset)'
    )


def test_player_events_resettable_simulation() -> None:
    """Verifies that full simulation correctly tags reset zaps and missiles."""
    from lfdata.model import GameEntity, GameTeam, GameEvent, LFGame
    from lfdata.model.gametypes.sm5_events import (
        SM5_EVENT_DOWNED_OPPONENT,
        SM5_EVENT_MISSILE_DOWN_OPPONENT,
    )

    game = LFGame(
        game_id='sm5_resettable_sim',
        game_type='SM5',
        duration=60000,
    )
    game.entities = [
        GameEntity(
            game_id='sm5_resettable_sim',
            entity_id='P1',
            type='player',
            desc='Player1',
            team_index=0,
            category=1,
        ),
        GameEntity(
            game_id='sm5_resettable_sim',
            entity_id='P2',
            type='player',
            desc='Player2',
            team_index=1,
            category=2,
        ),
    ]
    game.teams = [
        GameTeam(
            game_id='sm5_resettable_sim',
            team_index=0,
            desc='Fire Team',
            color_enum=11,
            color_desc='Fire',
            color_rgb='#FF5000',
        ),
        GameTeam(
            game_id='sm5_resettable_sim',
            team_index=1,
            desc='Earth Team',
            color_enum=12,
            color_desc='Earth',
            color_rgb='#00FF00',
        ),
    ]
    # P1 downs P2 at t=1000. Downtime total = 8000ms, safe = 4000ms.
    # P2 becomes resettable from 5000ms to 9000ms.
    # At t=6000ms, P1 zaps P2 again (P2 is in resettable state).
    # P2 downtime resets: safe until 10000ms, resettable 10000ms to 14000ms.
    # At t=11000ms, P1 missiles P2 (P2 is in resettable state).
    game.events = [
        GameEvent(
            time=1000,
            event_type=SM5_EVENT_DOWNED_OPPONENT,
            actor_entity_id='P1',
            target_entity_id='P2',
        ),
        GameEvent(
            time=6000,
            event_type=SM5_EVENT_DOWNED_OPPONENT,
            actor_entity_id='P1',
            target_entity_id='P2',
        ),
        GameEvent(
            time=11000,
            event_type=SM5_EVENT_MISSILE_DOWN_OPPONENT,
            actor_entity_id='P1',
            target_entity_id='P2',
        ),
    ]

    hud_gen = VisualElementGenerator(
        game=game,
        player_name='Player1',
        config={'show_hit_points_in_events': False},
    )

    assert len(hud_gen.player_event_log) == 3
    # First zap at 1000ms was against an active player:
    assert hud_gen.player_event_log[0].desc == 'Zapped Player2'
    assert hud_gen.player_event_log[0].time == 1000

    # Second zap at 6000ms was against a resettable player:
    assert hud_gen.player_event_log[1].desc == 'Zapped Player2 (Reset)'
    assert hud_gen.player_event_log[1].time == 6000

    # Third event at 11000ms was a missile against a resettable player:
    assert hud_gen.player_event_log[2].desc == 'Missiled Player2 (Reset)'
    assert hud_gen.player_event_log[2].time == 11000


def test_scoreboard_additional_values_in_generator() -> None:
    from lfdata.model import (
        GameEntity,
        GameEvent,
        GameTeam,
        LFGame,
        LFRole,
    )
    from lfdata.model.gametypes.sm5_events import (
        SM5_EVENT_ACTIVATE_NUKE,
        SM5_EVENT_DETONATE_NUKE,
        SM5_EVENT_DOWNED_OPPONENT,
        SM5_EVENT_MISSILE_DOWN_OPPONENT,
        SM5_EVENT_MISSION_START,
        SM5_EVENT_NUKE_CANCEL,
    )
    from lfdata.video.generator import VisualElementGenerator

    game = LFGame(game_id='test_add_sb_gen', game_type='SM5', duration=60000)
    game.teams = [
        GameTeam(game_id='test_add_sb_gen', team_index=0, desc='Red Team'),
        GameTeam(game_id='test_add_sb_gen', team_index=1, desc='Green Team'),
    ]
    game.entities = [
        GameEntity(
            game_id='test_add_sb_gen',
            entity_id='P1',
            type='player',
            desc='CmdrRed',
            team_index=0,
            category=LFRole.COMMANDER.role_id,
        ),
        GameEntity(
            game_id='test_add_sb_gen',
            entity_id='P2',
            type='player',
            desc='MedicGreen',
            team_index=1,
            category=LFRole.MEDIC.role_id,
        ),
        GameEntity(
            game_id='test_add_sb_gen',
            entity_id='P3',
            type='player',
            desc='CmdrGreen',
            team_index=1,
            category=LFRole.COMMANDER.role_id,
        ),
    ]
    game.events = [
        GameEvent(
            time=1000,
            event_type=SM5_EVENT_MISSION_START,
            action='0100',
        ),
        # P1 zaps P2 (medic)
        GameEvent(
            time=2000,
            event_type=SM5_EVENT_DOWNED_OPPONENT,
            actor_entity_id='P1',
            target_entity_id='P2',
            action='0206',
        ),
        # P1 missiles P2 (medic)
        GameEvent(
            time=4000,
            event_type=SM5_EVENT_MISSILE_DOWN_OPPONENT,
            actor_entity_id='P1',
            target_entity_id='P2',
            action='0306',
        ),
        # P1 activates and detonates nuke
        GameEvent(
            time=5000,
            event_type=SM5_EVENT_ACTIVATE_NUKE,
            actor_entity_id='P1',
            action='0404',
        ),
        GameEvent(
            time=8000,
            event_type=SM5_EVENT_DETONATE_NUKE,
            actor_entity_id='P1',
            action='0405',
        ),
        # P3 activates nuke, P1 cancels it by downing P3
        GameEvent(
            time=10000,
            event_type=SM5_EVENT_ACTIVATE_NUKE,
            actor_entity_id='P3',
            action='0404',
        ),
        GameEvent(
            time=12000,
            event_type=SM5_EVENT_DOWNED_OPPONENT,
            actor_entity_id='P1',
            target_entity_id='P3',
            action='0206',
        ),
        GameEvent(
            time=12000,
            event_type=SM5_EVENT_NUKE_CANCEL,
            actor_entity_id='P3',
            action='nuke cancel',
        ),
    ]

    hud_gen = VisualElementGenerator(game=game, player_name='CmdrRed')
    el = hud_gen._create_scoreboard_element(
        teams=hud_gen.snapshots[-1][2],
        players=hud_gen.snapshots[-1][1],
        time_ms=15000,
    )
    assert el is not None
    assert el.scoreboard_data is not None

    red_team = next(t for t in el.scoreboard_data.teams if t.team_index == 0)
    p1_data = next(p for p in red_team.players if p.codename == 'CmdrRed')

    assert p1_data.medic_hits == 3  # 1 zap + 2 missile
    assert p1_data.nukes_detonated == 1
    assert p1_data.nukes_activated == 1
    assert p1_data.nuke_cancels == 1
    assert p1_data.missiles_fired == 1
    assert p1_data.missiles_landed == 1
    assert p1_data.shots_landed == 2  # zap P2, zap P3
    assert p1_data.times_zapped_opponents == 2


def test_player_events_zap_double_targeted_player() -> None:
    from unittest.mock import MagicMock
    from lfdata.model import GameEvent, LFGame, LFRole
    from lfdata.model.gametypes.sm5_events import SM5_EVENT_DOWNED_OPPONENT
    from lfdata.replay.state import LFReplayPlayerState, LFReplayTeamState

    game = LFGame(
        game_id='test_zap_double_target',
        timestamp=datetime.now(),
        game_type='SM5',
    )
    config = {'show_hit_points_in_events': False}
    gen = VisualElementGenerator(
        game=game,
        player_name='PlayerT',
        config=config,
    )
    gen.entity_id = 'PT'
    gen.entity_names = {'PT': 'PlayerT', 'PA': 'PlayerA', 'PB': 'PlayerB'}

    mock_replay = MagicMock()
    pt_state = LFReplayPlayerState('PT', LFRole.SCOUT, 0)
    pa_state = LFReplayPlayerState('PA', LFRole.SCOUT, 1)
    pb_state = LFReplayPlayerState('PB', LFRole.SCOUT, 1)
    mock_replay.game_state.players = {
        'PT': pt_state,
        'PA': pa_state,
        'PB': pb_state,
    }
    mock_replay.game_state.teams = {
        0: LFReplayTeamState(0, 'Fire', '#ff0000'),
        1: LFReplayTeamState(1, 'Earth', '#00ff00'),
    }

    pt_prev1 = LFReplayPlayerState('PT', LFRole.SCOUT, 0)
    pt_prev1.hp = 1
    gen.snapshots = [(0, {'PT': pt_prev1}, {}), (0, {'PT': pt_prev1}, {})]

    # First zap downs PT at 1000ms
    ev1 = GameEvent(
        game_id='test_zap_double_target',
        time=1000,
        event_type=SM5_EVENT_DOWNED_OPPONENT,
        actor_entity_id='PA',
        target_entity_id='PT',
    )
    pt_state.hp = 0
    pt_state.downtime_ends_at_ms = 9000
    gen._process_hud_event_triggers(
        event=ev1,
        replay=mock_replay,
        desc='',
        resettable_player_ids=set(),
    )
    assert len(gen.player_event_log) == 1
    assert gen.player_event_log[0].desc == 'Zapped by PlayerA'

    # Second zap against PT at 1050ms (within 1s, PT already downed)
    pt_prev2 = LFReplayPlayerState('PT', LFRole.SCOUT, 0)
    pt_prev2.hp = 0
    pt_prev2.downtime_ends_at_ms = 9000
    gen.snapshots.append((1000, {'PT': pt_prev2}, {}))

    ev2 = GameEvent(
        game_id='test_zap_double_target',
        time=1050,
        event_type=SM5_EVENT_DOWNED_OPPONENT,
        actor_entity_id='PB',
        target_entity_id='PT',
    )
    gen._process_hud_event_triggers(
        event=ev2,
        replay=mock_replay,
        desc='',
        resettable_player_ids=set(),
    )
    assert len(gen.player_event_log) == 2
    assert gen.player_event_log[1].desc == 'Zapped by PlayerB (Double)'


def test_player_events_zap_double_actor_player() -> None:
    from unittest.mock import MagicMock
    from lfdata.model import GameEvent, LFGame, LFRole
    from lfdata.model.gametypes.sm5_events import SM5_EVENT_DOWNED_OPPONENT
    from lfdata.replay.state import LFReplayPlayerState, LFReplayTeamState

    game = LFGame(
        game_id='test_zap_double_actor',
        timestamp=datetime.now(),
        game_type='SM5',
    )
    config = {'show_hit_points_in_events': False}
    gen = VisualElementGenerator(
        game=game,
        player_name='PlayerB',
        config=config,
    )
    gen.entity_id = 'PB'
    gen.entity_names = {'PT': 'PlayerT', 'PA': 'PlayerA', 'PB': 'PlayerB'}

    mock_replay = MagicMock()
    pt_state = LFReplayPlayerState('PT', LFRole.SCOUT, 0)
    pa_state = LFReplayPlayerState('PA', LFRole.SCOUT, 1)
    pb_state = LFReplayPlayerState('PB', LFRole.SCOUT, 1)
    mock_replay.game_state.players = {
        'PT': pt_state,
        'PA': pa_state,
        'PB': pb_state,
    }
    mock_replay.game_state.teams = {
        0: LFReplayTeamState(0, 'Fire', '#ff0000'),
        1: LFReplayTeamState(1, 'Earth', '#00ff00'),
    }

    pt_prev1 = LFReplayPlayerState('PT', LFRole.SCOUT, 0)
    pt_prev1.hp = 1
    gen.snapshots = [(0, {'PT': pt_prev1}, {}), (0, {'PT': pt_prev1}, {})]

    # PlayerA downs PlayerT at 2000ms (PB is not involved, no player event)
    ev1 = GameEvent(
        game_id='test_zap_double_actor',
        time=2000,
        event_type=SM5_EVENT_DOWNED_OPPONENT,
        actor_entity_id='PA',
        target_entity_id='PT',
    )
    pt_state.hp = 0
    pt_state.downtime_ends_at_ms = 10000
    gen._process_hud_event_triggers(
        event=ev1,
        replay=mock_replay,
        desc='',
        resettable_player_ids=set(),
    )
    assert len(gen.player_event_log) == 0

    # PlayerB (focus player) zaps PlayerT at 2100ms (100ms later)
    pt_prev2 = LFReplayPlayerState('PT', LFRole.SCOUT, 0)
    pt_prev2.hp = 0
    pt_prev2.downtime_ends_at_ms = 10000
    gen.snapshots.append((2000, {'PT': pt_prev2}, {}))

    ev2 = GameEvent(
        game_id='test_zap_double_actor',
        time=2100,
        event_type=SM5_EVENT_DOWNED_OPPONENT,
        actor_entity_id='PB',
        target_entity_id='PT',
    )
    gen._process_hud_event_triggers(
        event=ev2,
        replay=mock_replay,
        desc='',
        resettable_player_ids=set(),
    )
    assert len(gen.player_event_log) == 1
    assert gen.player_event_log[0].desc == 'Zapped PlayerT (Double)'


def test_player_events_zap_double_friendly_fire() -> None:
    from unittest.mock import MagicMock
    from lfdata.model import GameEvent, LFGame, LFRole
    from lfdata.model.gametypes.sm5_events import SM5_EVENT_DOWNED_TEAM
    from lfdata.replay.state import LFReplayPlayerState, LFReplayTeamState

    game = LFGame(
        game_id='test_zap_double_friendly',
        timestamp=datetime.now(),
        game_type='SM5',
    )
    config = {'show_hit_points_in_events': False}
    gen = VisualElementGenerator(
        game=game,
        player_name='PlayerT',
        config=config,
    )
    gen.entity_id = 'PT'
    gen.entity_names = {'PT': 'PlayerT', 'PA': 'PlayerA', 'PB': 'PlayerB'}

    mock_replay = MagicMock()
    pt_state = LFReplayPlayerState('PT', LFRole.SCOUT, 0)
    pa_state = LFReplayPlayerState('PA', LFRole.SCOUT, 0)
    pb_state = LFReplayPlayerState('PB', LFRole.SCOUT, 0)
    mock_replay.game_state.players = {
        'PT': pt_state,
        'PA': pa_state,
        'PB': pb_state,
    }
    mock_replay.game_state.teams = {
        0: LFReplayTeamState(0, 'Fire', '#ff0000'),
    }

    pt_prev1 = LFReplayPlayerState('PT', LFRole.SCOUT, 0)
    pt_prev1.hp = 1
    gen.snapshots = [(0, {'PT': pt_prev1}, {}), (0, {'PT': pt_prev1}, {})]

    # Teammate PA downs PT
    ev1 = GameEvent(
        game_id='test_zap_double_friendly',
        time=1000,
        event_type=SM5_EVENT_DOWNED_TEAM,
        actor_entity_id='PA',
        target_entity_id='PT',
    )
    pt_state.hp = 0
    pt_state.downtime_ends_at_ms = 9000
    gen._process_hud_event_triggers(
        event=ev1,
        replay=mock_replay,
        desc='',
        resettable_player_ids=set(),
    )
    assert len(gen.player_event_log) == 1
    assert gen.player_event_log[0].desc == 'FRIENDLY zap by PlayerA'

    # Teammate PB double downs PT
    pt_prev2 = LFReplayPlayerState('PT', LFRole.SCOUT, 0)
    pt_prev2.hp = 0
    pt_prev2.downtime_ends_at_ms = 9000
    gen.snapshots.append((1000, {'PT': pt_prev2}, {}))

    ev2 = GameEvent(
        game_id='test_zap_double_friendly',
        time=1200,
        event_type=SM5_EVENT_DOWNED_TEAM,
        actor_entity_id='PB',
        target_entity_id='PT',
    )
    gen._process_hud_event_triggers(
        event=ev2,
        replay=mock_replay,
        desc='',
        resettable_player_ids=set(),
    )
    assert len(gen.player_event_log) == 2
    assert gen.player_event_log[1].desc == 'FRIENDLY zap by PlayerB (Double)'


def test_player_events_zap_double_third_zap_and_expiry() -> None:
    from unittest.mock import MagicMock
    from lfdata.model import GameEvent, LFGame, LFRole
    from lfdata.model.gametypes.sm5_events import SM5_EVENT_DOWNED_OPPONENT
    from lfdata.replay.state import LFReplayPlayerState, LFReplayTeamState

    game = LFGame(
        game_id='test_zap_double_third',
        timestamp=datetime.now(),
        game_type='SM5',
    )
    config = {'show_hit_points_in_events': False}
    gen = VisualElementGenerator(
        game=game,
        player_name='PlayerT',
        config=config,
    )
    gen.entity_id = 'PT'
    gen.entity_names = {
        'PT': 'PlayerT',
        'PA': 'PlayerA',
        'PB': 'PlayerB',
        'PC': 'PlayerC',
        'PD': 'PlayerD',
    }

    mock_replay = MagicMock()
    pt_state = LFReplayPlayerState('PT', LFRole.SCOUT, 0)
    mock_replay.game_state.players = {
        'PT': pt_state,
        'PA': LFReplayPlayerState('PA', LFRole.SCOUT, 1),
        'PB': LFReplayPlayerState('PB', LFRole.SCOUT, 1),
        'PC': LFReplayPlayerState('PC', LFRole.SCOUT, 1),
        'PD': LFReplayPlayerState('PD', LFRole.SCOUT, 1),
    }
    mock_replay.game_state.teams = {
        0: LFReplayTeamState(0, 'Fire', '#ff0000'),
        1: LFReplayTeamState(1, 'Earth', '#00ff00'),
    }

    pt_prev = LFReplayPlayerState('PT', LFRole.SCOUT, 0)
    pt_prev.hp = 1
    gen.snapshots = [(0, {'PT': pt_prev}, {}), (0, {'PT': pt_prev}, {})]

    # Zap 1: downs PT at 1000ms
    ev1 = GameEvent(
        game_id='test_zap_double_third',
        time=1000,
        event_type=SM5_EVENT_DOWNED_OPPONENT,
        actor_entity_id='PA',
        target_entity_id='PT',
    )
    pt_state.hp = 0
    pt_state.downtime_ends_at_ms = 9000
    gen._process_hud_event_triggers(
        event=ev1,
        replay=mock_replay,
        desc='',
        resettable_player_ids=set(),
    )

    # Zap 2: double down at 1050ms
    pt_prev_down = LFReplayPlayerState('PT', LFRole.SCOUT, 0)
    pt_prev_down.hp = 0
    pt_prev_down.downtime_ends_at_ms = 9000
    gen.snapshots.append((1000, {'PT': pt_prev_down}, {}))

    ev2 = GameEvent(
        game_id='test_zap_double_third',
        time=1050,
        event_type=SM5_EVENT_DOWNED_OPPONENT,
        actor_entity_id='PB',
        target_entity_id='PT',
    )
    gen._process_hud_event_triggers(
        event=ev2,
        replay=mock_replay,
        desc='',
        resettable_player_ids=set(),
    )

    # Zap 3: third zap at 1100ms (within 1s, but 3rd zap -> not Double)
    gen.snapshots.append((1050, {'PT': pt_prev_down}, {}))
    ev3 = GameEvent(
        game_id='test_zap_double_third',
        time=1100,
        event_type=SM5_EVENT_DOWNED_OPPONENT,
        actor_entity_id='PC',
        target_entity_id='PT',
    )
    gen._process_hud_event_triggers(
        event=ev3,
        replay=mock_replay,
        desc='',
        resettable_player_ids=set(),
    )

    # Zap 4: zap at 2500ms (>1000ms since down -> expired, not Double)
    gen.snapshots.append((1100, {'PT': pt_prev_down}, {}))
    ev4 = GameEvent(
        game_id='test_zap_double_third',
        time=2500,
        event_type=SM5_EVENT_DOWNED_OPPONENT,
        actor_entity_id='PD',
        target_entity_id='PT',
    )
    gen._process_hud_event_triggers(
        event=ev4,
        replay=mock_replay,
        desc='',
        resettable_player_ids=set(),
    )

    assert len(gen.player_event_log) == 4
    assert gen.player_event_log[0].desc == 'Zapped by PlayerA'
    assert gen.player_event_log[1].desc == 'Zapped by PlayerB (Double)'
    assert gen.player_event_log[2].desc == 'Zapped by PlayerC'
    assert gen.player_event_log[3].desc == 'Zapped by PlayerD'


def test_player_events_missile_damage_resettable() -> None:
    from unittest.mock import MagicMock
    from lfdata.model import GameEvent, LFGame, LFRole
    from lfdata.model.gametypes.sm5_events import (
        SM5_EVENT_MISSILE_DAMAGE_OPPONENT,
        SM5_EVENT_MISSILE_DAMAGE_TEAM,
    )
    from lfdata.replay.state import LFReplayPlayerState, LFReplayTeamState

    game = LFGame(
        game_id='test_missile_dmg_resettable',
        timestamp=datetime.now(),
        game_type='SM5',
    )
    config = {'show_hit_points_in_events': False}
    gen = VisualElementGenerator(
        game=game,
        player_name='Player1',
        config=config,
    )
    gen.entity_id = 'P1'
    gen.entity_names = {'P1': 'Player1', 'P2': 'Player2', 'P3': 'Player3'}

    mock_replay = MagicMock()
    p1_state = LFReplayPlayerState('P1', LFRole.SCOUT, 0)
    p2_state = LFReplayPlayerState('P2', LFRole.SCOUT, 1)
    p3_state = LFReplayPlayerState('P3', LFRole.SCOUT, 0)
    mock_replay.game_state.players = {
        'P1': p1_state,
        'P2': p2_state,
        'P3': p3_state,
    }
    mock_replay.game_state.teams = {
        0: LFReplayTeamState(0, 'Fire', '#ff0000'),
        1: LFReplayTeamState(1, 'Earth', '#00ff00'),
    }
    gen.snapshots = [(0, {}, {}), (0, {}, {})]

    # Opponent missile damage while P2 is resettable
    ev1 = GameEvent(
        game_id='test_missile_dmg_resettable',
        time=3000,
        event_type=SM5_EVENT_MISSILE_DAMAGE_OPPONENT,
        actor_entity_id='P1',
        target_entity_id='P2',
    )
    gen._process_hud_event_triggers(
        event=ev1,
        replay=mock_replay,
        desc='',
        resettable_player_ids={'P2'},
    )
    assert len(gen.player_event_log) == 1
    assert gen.player_event_log[0].desc == 'Missiled Player2 (Reset)'

    # Friendly missile damage while P3 is resettable
    ev2 = GameEvent(
        game_id='test_missile_dmg_resettable',
        time=4000,
        event_type=SM5_EVENT_MISSILE_DAMAGE_TEAM,
        actor_entity_id='P1',
        target_entity_id='P3',
    )
    gen._process_hud_event_triggers(
        event=ev2,
        replay=mock_replay,
        desc='',
        resettable_player_ids={'P3'},
    )
    assert len(gen.player_event_log) == 2
    assert gen.player_event_log[1].desc == 'FRIENDLY missile Player3 (Reset)'


def test_player_events_double_down_simulation() -> None:
    from lfdata.model import GameEntity, GameEvent, GameTeam, LFGame
    from lfdata.model.gametypes.sm5_events import SM5_EVENT_DOWNED_OPPONENT

    game = LFGame(
        game_id='sm5_double_down_sim',
        game_type='SM5',
        duration=60000,
    )
    game.entities = [
        GameEntity(
            game_id='sm5_double_down_sim',
            entity_id='P1',
            type='player',
            desc='Player1',
            team_index=0,
            category=1,
        ),
        GameEntity(
            game_id='sm5_double_down_sim',
            entity_id='P2',
            type='player',
            desc='Player2',
            team_index=1,
            category=2,
        ),
    ]
    game.teams = [
        GameTeam(
            game_id='sm5_double_down_sim',
            team_index=0,
            desc='Fire Team',
            color_enum=11,
            color_desc='Fire',
            color_rgb='#FF5000',
        ),
        GameTeam(
            game_id='sm5_double_down_sim',
            team_index=1,
            desc='Earth Team',
            color_enum=12,
            color_desc='Earth',
            color_rgb='#00FF00',
        ),
    ]
    # P1 downs P2 at t=1000ms.
    # P1 zaps P2 again at t=1200ms (within 1s, P2 already downed -> Double).
    # At t=6000ms, P2 is in resettable state -> Reset.
    game.events = [
        GameEvent(
            time=1000,
            event_type=SM5_EVENT_DOWNED_OPPONENT,
            actor_entity_id='P1',
            target_entity_id='P2',
        ),
        GameEvent(
            time=1200,
            event_type=SM5_EVENT_DOWNED_OPPONENT,
            actor_entity_id='P1',
            target_entity_id='P2',
        ),
        GameEvent(
            time=6000,
            event_type=SM5_EVENT_DOWNED_OPPONENT,
            actor_entity_id='P1',
            target_entity_id='P2',
        ),
    ]

    hud_gen_p1 = VisualElementGenerator(
        game=game,
        player_name='Player1',
        config={'show_hit_points_in_events': False},
    )
    assert len(hud_gen_p1.player_event_log) == 3
    assert hud_gen_p1.player_event_log[0].desc == 'Zapped Player2'
    assert hud_gen_p1.player_event_log[1].desc == 'Zapped Player2 (Double)'
    assert hud_gen_p1.player_event_log[2].desc == 'Zapped Player2 (Reset)'

    hud_gen_p2 = VisualElementGenerator(
        game=game,
        player_name='Player2',
        config={'show_hit_points_in_events': False},
    )
    assert len(hud_gen_p2.player_event_log) == 3
    assert hud_gen_p2.player_event_log[0].desc == 'Zapped by Player1'
    assert hud_gen_p2.player_event_log[1].desc == 'Zapped by Player1 (Double)'
    assert hud_gen_p2.player_event_log[2].desc == 'Zapped by Player1 (Reset)'


def _find_time_text(elements: list) -> str:
    el = next((e for e in elements if e.formatted_text == '{{ time }}'), None)
    assert el is not None
    return el.text


def test_game_timer_remaining_mode_and_last_second() -> None:
    from datetime import datetime
    from lfdata.model import GameEntity, GameEvent, GameTeam, LFGame
    from lfdata.model.gametypes.sm5_events import (
        SM5_EVENT_MISSION_END,
        SM5_EVENT_MISSION_START,
    )
    from lfdata.video.generator import VisualElementGenerator

    game = LFGame(
        game_id='test_timer_rem',
        timestamp=datetime.now(),
        game_type='SM5',
        duration=900000,
    )
    game.teams = [
        GameTeam(
            game_id='test_timer_rem',
            team_index=0,
            desc='Fire Team',
            color_enum=11,
            color_desc='Fire',
            color_rgb='#FF5000',
        )
    ]
    game.entities = [
        GameEntity(
            game_id='test_timer_rem',
            entity_id='C1',
            type='player',
            desc='Player1',
            team_index=0,
            level=1,
            category=1,
            battlesuit='Maverick',
        )
    ]
    game.events = [
        GameEvent(
            game_id='test_timer_rem',
            time=0,
            event_type=SM5_EVENT_MISSION_START,
            action='start',
            raw_message='',
        )
    ]

    hud_gen = VisualElementGenerator(game, 'Player1')

    assert _find_time_text(hud_gen.generate_at(-500)) == '15:00'
    assert _find_time_text(hud_gen.generate_at(0)) == '15:00'
    assert _find_time_text(hud_gen.generate_at(61000)) == '13:59'
    assert hud_gen.current_variables['time'] == '13:59'

    # 1.000s remaining -> MM:SS
    assert _find_time_text(hud_gen.generate_at(899000)) == '00:01'

    # Last second (< 1000ms remaining) -> SS:ss (centiseconds)
    assert _find_time_text(hud_gen.generate_at(899001)) == '00:99'
    assert hud_gen.current_variables['time'] == '00:99'
    assert _find_time_text(hud_gen.generate_at(899500)) == '00:50'
    assert _find_time_text(hud_gen.generate_at(899990)) == '00:01'
    assert _find_time_text(hud_gen.generate_at(899999)) == '00:00'

    # At and past end -> 00:00
    assert _find_time_text(hud_gen.generate_at(900000)) == '00:00'
    assert _find_time_text(hud_gen.generate_at(905000)) == '00:00'

    # Early game end stops countdown at remaining time
    game.events.append(
        GameEvent(
            game_id='test_timer_rem',
            time=600000,
            event_type=SM5_EVENT_MISSION_END,
            action='end',
            raw_message='',
        )
    )
    hud_early = VisualElementGenerator(game, 'Player1')
    assert _find_time_text(hud_early.generate_at(605000)) == '05:00'


def test_game_timer_elapsed_mode() -> None:
    from datetime import datetime
    from lfdata.model import GameEntity, GameEvent, GameTeam, LFGame
    from lfdata.model.gametypes.sm5_events import (
        SM5_EVENT_MISSION_END,
        SM5_EVENT_MISSION_START,
    )
    from lfdata.video.generator import VisualElementGenerator

    game = LFGame(
        game_id='test_timer_el',
        timestamp=datetime.now(),
        game_type='SM5',
        duration=900000,
    )
    game.teams = [
        GameTeam(
            game_id='test_timer_el',
            team_index=0,
            desc='Fire Team',
            color_enum=11,
            color_desc='Fire',
            color_rgb='#FF5000',
        )
    ]
    game.entities = [
        GameEntity(
            game_id='test_timer_el',
            entity_id='C1',
            type='player',
            desc='Player1',
            team_index=0,
            level=1,
            category=1,
            battlesuit='Maverick',
        )
    ]
    game.events = [
        GameEvent(
            game_id='test_timer_el',
            time=0,
            event_type=SM5_EVENT_MISSION_START,
            action='start',
            raw_message='',
        )
    ]

    cfg = {'elements': {'time': {'mode': 'elapsed'}}}
    hud_gen = VisualElementGenerator(game, 'Player1', config=cfg)

    assert _find_time_text(hud_gen.generate_at(-500)) == '00:00'
    assert _find_time_text(hud_gen.generate_at(0)) == '00:00'
    assert _find_time_text(hud_gen.generate_at(61000)) == '01:01'
    assert hud_gen.current_variables['time'] == '01:01'
    assert _find_time_text(hud_gen.generate_at(899500)) == '14:59'
    assert _find_time_text(hud_gen.generate_at(905000)) == '15:00'

    # Early game end stops elapsed timer
    game.events.append(
        GameEvent(
            game_id='test_timer_el',
            time=600000,
            event_type=SM5_EVENT_MISSION_END,
            action='end',
            raw_message='',
        )
    )
    hud_early = VisualElementGenerator(game, 'Player1', config=cfg)
    assert _find_time_text(hud_early.generate_at(605000)) == '10:00'


def test_player_events_medic_hit_suffix() -> None:
    game = LFGame(game_id='sm5_medic_hit_test', game_type='SM5')
    game.entities = [
        GameEntity(
            game_id='sm5_medic_hit_test',
            entity_id='P1',
            desc='Player1',
            type='player',
            team_index=0,
            category=LFRole.HEAVY.role_id,
        ),
        GameEntity(
            game_id='sm5_medic_hit_test',
            entity_id='P2',
            desc='MedTarget',
            type='player',
            team_index=1,
            category=LFRole.MEDIC.role_id,
        ),
    ]
    game.teams = [
        GameTeam(
            game_id='sm5_medic_hit_test',
            team_index=0,
            desc='Fire Team',
            color_enum=11,
            color_desc='Fire',
            color_rgb='#FF5000',
        ),
        GameTeam(
            game_id='sm5_medic_hit_test',
            team_index=1,
            desc='Earth Team',
            color_enum=12,
            color_desc='Earth',
            color_rgb='#00FF00',
        ),
    ]
    # Heavy (3 HP) zaps Medic twice (bundled x2), then Medic zaps Heavy,
    # then Heavy zaps Medic while resettable at t=6000ms.
    game.events = [
        GameEvent(
            time=1000,
            event_type=SM5_EVENT_DOWNED_OPPONENT,
            actor_entity_id='P1',
            target_entity_id='P2',
        ),
        GameEvent(
            time=2500,
            event_type=SM5_EVENT_DOWNED_OPPONENT,
            actor_entity_id='P1',
            target_entity_id='P2',
        ),
        GameEvent(
            time=3000,
            event_type=SM5_EVENT_DAMAGED_OPPONENT,
            actor_entity_id='P2',
            target_entity_id='P1',
        ),
        GameEvent(
            time=7000,
            event_type=SM5_EVENT_DOWNED_OPPONENT,
            actor_entity_id='P1',
            target_entity_id='P2',
        ),
    ]

    hud_p1 = VisualElementGenerator(
        game=game,
        player_name='Player1',
        config={'show_hit_points_in_events': False},
    )
    assert len(hud_p1.player_event_log) == 3
    assert hud_p1.player_event_log[0].desc == 'Zapped MedTarget (MEDIC HIT)'
    assert hud_p1.player_event_log[0].updates[-1].desc == (
        'Zapped x2 MedTarget (MEDIC HIT)'
    )
    assert hud_p1.player_event_log[1].desc == 'Zapped by MedTarget'
    assert hud_p1.player_event_log[2].desc == (
        'Zapped MedTarget (Reset) (MEDIC HIT)'
    )

    # When the focus player IS the medic and gets zapped, no (MEDIC HIT).
    hud_p2 = VisualElementGenerator(
        game=game,
        player_name='MedTarget',
        config={'show_hit_points_in_events': False},
    )
    assert hud_p2.player_event_log[0].desc == 'Zapped by Player1'
    assert hud_p2.player_event_log[0].updates[-1].desc == 'Zapped x2 by Player1'
    assert hud_p2.player_event_log[1].desc == 'Zapped Player1'
    assert hud_p2.player_event_log[2].desc == 'Zapped by Player1 (Reset)'


def test_important_event_elimination_includes_role() -> None:
    game = LFGame(game_id='sm5_elim_role_test', game_type='SM5')
    game.entities = [
        GameEntity(
            game_id='sm5_elim_role_test',
            entity_id='P1',
            desc='Player1',
            type='player',
            team_index=0,
            category=LFRole.HEAVY.role_id,
        ),
        GameEntity(
            game_id='sm5_elim_role_test',
            entity_id='P2',
            desc='Player2',
            type='player',
            team_index=1,
            category=LFRole.SCOUT.role_id,
        ),
        GameEntity(
            game_id='sm5_elim_role_test',
            entity_id='P3',
            desc='Player3',
            type='player',
            team_index=1,
            category=0,
        ),
    ]
    game.teams = [
        GameTeam(
            game_id='sm5_elim_role_test',
            team_index=0,
            desc='Fire Team',
            color_enum=11,
            color_desc='Fire',
            color_rgb='#FF5000',
        ),
        GameTeam(
            game_id='sm5_elim_role_test',
            team_index=1,
            desc='Earth Team',
            color_enum=12,
            color_desc='Earth',
            color_rgb='#00FF00',
        ),
    ]
    # Scout (P2) starts with 15 lives; 15 downs eliminate P2.
    # P3 has category=0 (no role); give P3 1 life via PlayerStateHistory or
    # just check P2 elimination and P3 if eliminated.
    events = [
        GameEvent(
            time=1000 + i * 10000,
            event_type=SM5_EVENT_DOWNED_OPPONENT,
            actor_entity_id='P1',
            target_entity_id='P2',
        )
        for i in range(15)
    ]
    game.events = events

    hud = VisualElementGenerator(game=game, player_name='Player1')
    elim_descs = [
        ev.desc
        for ev in hud.event_log
        if ev.is_important and 'eliminated' in ev.desc
    ]
    assert 'Scout Player2 eliminated' in elim_descs


def test_game_event_role_prefix_stays_uncolored() -> None:
    game = LFGame(
        game_id='sm5_role_color_test', game_type='SM5', duration=300000
    )
    game.entities = [
        GameEntity(
            game_id='sm5_role_color_test',
            entity_id='P1',
            desc='Player1',
            type='player',
            team_index=0,
            category=LFRole.MEDIC.role_id,
        ),
        GameEntity(
            game_id='sm5_role_color_test',
            entity_id='P2',
            desc='Medic',
            type='player',
            team_index=1,
            category=LFRole.SCOUT.role_id,
        ),
    ]
    game.teams = [
        GameTeam(
            game_id='sm5_role_color_test',
            team_index=0,
            desc='Fire Team',
            color_enum=11,
            color_desc='Fire',
            color_rgb='#FF5000',
        ),
        GameTeam(
            game_id='sm5_role_color_test',
            team_index=1,
            desc='Earth Team',
            color_enum=12,
            color_desc='Earth',
            color_rgb='#00FF00',
        ),
    ]
    # Medic (P1) starts with 20 lives; 20 downs eliminate P1.
    game.events = [
        GameEvent(
            time=1000 + i * 10000,
            event_type=SM5_EVENT_DOWNED_OPPONENT,
            actor_entity_id='P2',
            target_entity_id='P1',
        )
        for i in range(20)
    ]

    hud = VisualElementGenerator(game=game, player_name='Player1')
    elim_events = [
        ev
        for ev in hud.event_log
        if ev.is_important and 'eliminated' in ev.desc
    ]
    assert len(elim_events) == 1
    assert elim_events[0].desc == 'Medic Player1 eliminated'
    assert elim_events[0].segments == [
        ('Medic ', None),
        ('Player1', 'Player1'),
        (' eliminated', None),
    ]

    elim_time = elim_events[0].time
    elements = hud.generate_at(elim_time)
    game_event_els = [
        el for el in elements if el.text == 'Medic Player1 eliminated'
    ]
    assert len(game_event_els) == 1
    assert game_event_els[0].text_segments == [
        ('Medic ', None),
        ('Player1', '#FF5000'),
        (' eliminated', None),
    ]
    assert game_event_els[0].player_to_color is None

    hud_no_color = VisualElementGenerator(
        game=game,
        player_name='Player1',
        config={'player_events_in_color': False},
    )
    elements_no_color = hud_no_color.generate_at(elim_time)
    no_color_els = [
        el for el in elements_no_color if el.text == 'Medic Player1 eliminated'
    ]
    assert len(no_color_els) == 1
    assert no_color_els[0].text_segments is None
    assert no_color_els[0].player_to_color is None


def test_team_score_diff_element() -> None:
    game = LFGame(game_id='sm5_score_diff_test', game_type='SM5')
    game.entities = [
        GameEntity(
            game_id='sm5_score_diff_test',
            entity_id='P1',
            desc='Player1',
            type='player',
            team_index=0,
            category=LFRole.HEAVY.role_id,
        ),
        GameEntity(
            game_id='sm5_score_diff_test',
            entity_id='P2',
            desc='Player2',
            type='player',
            team_index=1,
            category=LFRole.SCOUT.role_id,
        ),
    ]
    game.teams = [
        GameTeam(
            game_id='sm5_score_diff_test',
            team_index=0,
            desc='Fire Team',
            color_enum=11,
            color_desc='Fire',
            color_rgb='#FF5000',
        ),
        GameTeam(
            game_id='sm5_score_diff_test',
            team_index=1,
            desc='Earth Team',
            color_enum=12,
            color_desc='Earth',
            color_rgb='#00FF00',
        ),
    ]
    # t=1000: P1 zaps P2 (+100 to team 0, -20 to team 1 -> diff 120, Fire ahead)
    # t=3000: P2 zaps P1 (+100 to team 1, -20 to team 0 -> tied 80-80 -> empty)
    # t=5000: P2 zaps P1 (+100 to team 1, -20 to team 0 -> diff 120, Earth ahead)
    game.events = [
        GameEvent(
            time=1000,
            event_type=SM5_EVENT_DAMAGED_OPPONENT,
            actor_entity_id='P1',
            target_entity_id='P2',
        ),
        GameEvent(
            time=3000,
            event_type=SM5_EVENT_DOWNED_OPPONENT,
            actor_entity_id='P2',
            target_entity_id='P1',
        ),
        GameEvent(
            time=5000,
            event_type=SM5_EVENT_DOWNED_OPPONENT,
            actor_entity_id='P2',
            target_entity_id='P1',
        ),
    ]

    cfg = {
        'elements': {
            'team_score_diff': {
                'enabled': True,
                'x': 0.5,
                'y': 0.1,
            }
        }
    }
    hud = VisualElementGenerator(game=game, player_name='Player1', config=cfg)

    def _get_diff_el(t_ms: int):
        els = hud.generate_at(t_ms)
        return next(
            (e for e in els if e.formatted_text == '{{ team_score_diff }}'),
            None,
        )

    el_1500 = _get_diff_el(1500)
    assert el_1500 is not None
    assert el_1500.text == '120'
    assert el_1500.text_segments == [('120', '#FF5000')]

    el_3500 = _get_diff_el(3500)
    assert el_3500 is not None
    assert el_3500.text == ''
    assert el_3500.text_segments is None

    el_5500 = _get_diff_el(5500)
    assert el_5500 is not None
    assert el_5500.text == '120'
    assert el_5500.text_segments == [('120', '#00FF00')]

    # Laserball always returns empty string for team_score_diff.
    lb_game = LFGame(game_id='lb_score_diff_test', game_type='Laserball')
    lb_game.entities = [
        GameEntity(
            game_id='lb_score_diff_test',
            entity_id='P1',
            desc='Player1',
            type='player',
            team_index=0,
        ),
        GameEntity(
            game_id='lb_score_diff_test',
            entity_id='P2',
            desc='Player2',
            type='player',
            team_index=1,
        ),
    ]
    lb_game.teams = [
        GameTeam(
            game_id='lb_score_diff_test',
            team_index=0,
            desc='Fire Team',
            color_enum=11,
            color_desc='Fire',
            color_rgb='#FF5000',
        ),
        GameTeam(
            game_id='lb_score_diff_test',
            team_index=1,
            desc='Earth Team',
            color_enum=12,
            color_desc='Earth',
            color_rgb='#00FF00',
        ),
    ]
    lb_game.events = [
        GameEvent(
            time=1000,
            event_type=LASERBALL_EVENT_GOAL,
            actor_entity_id='P1',
        )
    ]
    lb_hud = VisualElementGenerator(
        game=lb_game, player_name='Player1', config=cfg
    )
    lb_els = lb_hud.generate_at(1500)
    lb_diff = next(
        (e for e in lb_els if e.formatted_text == '{{ team_score_diff }}'),
        None,
    )
    assert lb_diff is not None
    assert lb_diff.text == ''
    assert lb_diff.text_segments is None


def test_team_score_momentum_element(tmp_path) -> None:
    from lfdata.video.cache import ReplaySnapshotCache

    game = LFGame(
        game_id='sm5_momentum_test',
        game_type='SM5',
        duration=10000,
    )
    game.entities = [
        GameEntity(
            game_id='sm5_momentum_test',
            entity_id='P1',
            desc='Player1',
            type='player',
            team_index=0,
            category=LFRole.HEAVY.role_id,
        ),
        GameEntity(
            game_id='sm5_momentum_test',
            entity_id='P2',
            desc='Player2',
            type='player',
            team_index=1,
            category=LFRole.SCOUT.role_id,
        ),
    ]
    game.teams = [
        GameTeam(
            game_id='sm5_momentum_test',
            team_index=0,
            desc='Fire Team',
            color_enum=11,
            color_desc='Fire',
            color_rgb='#FF5000',
        ),
        GameTeam(
            game_id='sm5_momentum_test',
            team_index=1,
            desc='Earth Team',
            color_enum=12,
            color_desc='Earth',
            color_rgb='#00FF00',
        ),
    ]
    # t=2000: P1 zaps P2 (+100 to team 0, -20 to team 1 -> diff +120)
    # t=5000: P2 zaps P1 x2 at same timestamp (+200 to team 1, -40 to team 0
    #         -> net team0=60, team1=180, diff -120; then t=7000 P2 zaps P1
    #         again -> team0=40, team1=280, diff -240 (peak abs diff 240))
    game.events = [
        GameEvent(
            time=2000,
            event_type=SM5_EVENT_DAMAGED_OPPONENT,
            actor_entity_id='P1',
            target_entity_id='P2',
        ),
        GameEvent(
            time=5000,
            event_type=SM5_EVENT_DOWNED_OPPONENT,
            actor_entity_id='P2',
            target_entity_id='P1',
        ),
        GameEvent(
            time=5000,
            event_type=SM5_EVENT_DOWNED_OPPONENT,
            actor_entity_id='P2',
            target_entity_id='P1',
        ),
        GameEvent(
            time=7000,
            event_type=SM5_EVENT_DOWNED_OPPONENT,
            actor_entity_id='P2',
            target_entity_id='P1',
        ),
    ]

    # Disabled by default
    default_hud = VisualElementGenerator(
        game=game, player_name='Player1', use_cache=False
    )
    default_els = default_hud.generate_at(3000)
    assert not any(e.element_type == 'team_score_momentum' for e in default_els)

    cfg = {
        'pregame_delay_ms': 1000,
        'elements': {
            'team_score_momentum': {
                'enabled': True,
                'x': 0.2,
                'y': 0.8,
                'extents': [0.5, 0.1],
                'align': 'center',
                'scale': 'logarithmic',
                'opacity': 0.75,
            }
        },
    }
    cache = ReplaySnapshotCache(cache_dir=tmp_path)
    hud = VisualElementGenerator(
        game=game, player_name='Player1', config=cfg, cache=cache
    )

    # Coalesced timestamps: 0, 2000, 5000, 7000
    assert [(p.time_ms, p.score_diff) for p in hud.momentum_history] == [
        (0, 0),
        (2000, 120),
        (5000, -120),
        (7000, -240),
    ]
    assert hud.momentum_max_abs_diff == 240

    # At video time 3500ms (with 1000ms pregame -> 2500ms game time),
    # max_abs_diff still uses the whole-game maximum (240 from t=7000).
    els = hud.generate_at(3500)
    mom_el = next(
        (e for e in els if e.element_type == 'team_score_momentum'), None
    )
    assert mom_el is not None
    assert mom_el.x == 0.2
    assert mom_el.y == 0.8
    assert mom_el.extents == [0.5, 0.1]
    assert mom_el.align == 'center'
    assert mom_el.alpha == pytest.approx(0.75)
    assert mom_el.momentum_data is not None
    assert mom_el.momentum_data.max_abs_diff == 240
    assert mom_el.momentum_data.elapsed_ms == 2500
    assert mom_el.momentum_data.total_game_ms == 10000
    assert mom_el.momentum_data.team1_color_rgb == '#FF5000'
    assert mom_el.momentum_data.team2_color_rgb == '#00FF00'
    assert mom_el.momentum_data.scale == 'logarithmic'

    # Cache hit reloads snapshots and still computes momentum history
    hud_cached = VisualElementGenerator(
        game=game, player_name='Player1', config=cfg, cache=cache
    )
    assert hud_cached.momentum_max_abs_diff == 240
    assert len(hud_cached.momentum_history) == 4

    # Laserball game uses goal difference
    lb_game = LFGame(
        game_id='lb_momentum_test', game_type='Laserball', duration=60000
    )
    lb_game.entities = [
        GameEntity(
            game_id='lb_momentum_test',
            entity_id='P1',
            desc='Player1',
            type='player',
            team_index=0,
        ),
        GameEntity(
            game_id='lb_momentum_test',
            entity_id='P2',
            desc='Player2',
            type='player',
            team_index=1,
        ),
    ]
    lb_game.teams = [
        GameTeam(
            game_id='lb_momentum_test',
            team_index=0,
            desc='Red',
            color_enum=1,
            color_desc='Red',
            color_rgb='#FF0000',
        ),
        GameTeam(
            game_id='lb_momentum_test',
            team_index=1,
            desc='Blue',
            color_enum=2,
            color_desc='Blue',
            color_rgb='#0000FF',
        ),
    ]
    lb_game.events = [
        GameEvent(
            time=10000,
            event_type=LASERBALL_EVENT_GOAL,
            actor_entity_id='P1',
        ),
        GameEvent(
            time=20000,
            event_type=LASERBALL_EVENT_GOAL,
            actor_entity_id='P2',
        ),
        GameEvent(
            time=30000,
            event_type=LASERBALL_EVENT_GOAL,
            actor_entity_id='P2',
        ),
    ]
    lb_hud = VisualElementGenerator(
        game=lb_game, player_name='Player1', config=cfg, use_cache=False
    )
    assert lb_hud.momentum_max_abs_diff == 1
    assert [(p.time_ms, p.score_diff) for p in lb_hud.momentum_history] == [
        (0, 0),
        (10000, 1),
        (20000, 0),
        (30000, -1),
    ]

    # Single-team game does not emit momentum element
    single_game = LFGame(
        game_id='single_team_mom', game_type='SM5', duration=10000
    )
    single_game.entities = [game.entities[0]]
    single_game.teams = [game.teams[0]]
    single_hud = VisualElementGenerator(
        game=single_game, player_name='Player1', config=cfg, use_cache=False
    )
    assert not any(
        e.element_type == 'team_score_momentum'
        for e in single_hud.generate_at(5000)
    )


def test_player_events_activate_rapid_fire() -> None:
    game = LFGame(game_id='sm5_rapid_fire_ev', game_type='SM5')
    game.entities = [
        GameEntity(
            game_id='sm5_rapid_fire_ev',
            entity_id='P1',
            desc='Player1',
            type='player',
            team_index=0,
            category=LFRole.SCOUT.role_id,
        ),
        GameEntity(
            game_id='sm5_rapid_fire_ev',
            entity_id='P2',
            desc='Player2',
            type='player',
            team_index=1,
            category=LFRole.SCOUT.role_id,
        ),
    ]
    game.teams = [
        GameTeam(
            game_id='sm5_rapid_fire_ev',
            team_index=0,
            desc='Fire Team',
            color_enum=11,
            color_desc='Fire',
            color_rgb='#FF5000',
        ),
        GameTeam(
            game_id='sm5_rapid_fire_ev',
            team_index=1,
            desc='Earth Team',
            color_enum=12,
            color_desc='Earth',
            color_rgb='#00FF00',
        ),
    ]
    game.events = [
        GameEvent(
            time=2000,
            event_type=SM5_EVENT_ACTIVATE_RAPID_FIRE,
            actor_entity_id='P1',
        ),
        GameEvent(
            time=4000,
            event_type=SM5_EVENT_ACTIVATE_RAPID_FIRE,
            actor_entity_id='P2',
        ),
    ]

    hud_p1 = VisualElementGenerator(game=game, player_name='Player1')
    assert len(hud_p1.player_event_log) == 1
    assert hud_p1.player_event_log[0].time == 2000
    assert hud_p1.player_event_log[0].desc == 'Activated rapid fire'


def test_hitpoints_counter_brightness_when_down_or_resettable() -> None:
    game = LFGame(game_id='hp_dim_test', game_type='SM5')
    game.entities = [
        GameEntity(
            game_id='hp_dim_test',
            entity_id='P1',
            desc='Player1',
            type='player',
            team_index=0,
            category=1,  # Commander
        ),
        GameEntity(
            game_id='hp_dim_test',
            entity_id='P2',
            desc='Player2',
            type='player',
            team_index=1,
            category=3,  # Scout
        ),
    ]
    game.teams = [
        GameTeam(
            game_id='hp_dim_test',
            team_index=0,
            desc='Fire',
            color_enum=11,
            color_desc='Fire',
            color_rgb='#FF0000',
        ),
        GameTeam(
            game_id='hp_dim_test',
            team_index=1,
            desc='Earth',
            color_enum=12,
            color_desc='Earth',
            color_rgb='#00FF00',
        ),
    ]
    game.events = [
        GameEvent(
            time=1000,
            event_type=SM5_EVENT_DOWNED_OPPONENT,
            actor_entity_id='P2',
            target_entity_id='P1',
        ),
    ]

    hud = VisualElementGenerator(game=game, player_name='Player1')
    # Up at 500ms -> brightness 1.0
    els_up = hud.generate_at(500)
    hp_up = next(el for el in els_up if el.icon == 'shields')
    assert hp_up.brightness == 1.0

    # Down (safe) at 2000ms -> brightness 0.5, value 0
    els_down = hud.generate_at(2000)
    hp_down = next(el for el in els_down if el.icon == 'shields')
    assert hp_down.brightness == 0.5
    assert hp_down.current_value == 0

    # Resettable at 6000ms -> brightness 0.5, value 3 (replenished)
    els_res = hud.generate_at(6000)
    hp_res = next(el for el in els_res if el.icon == 'shields')
    assert hp_res.brightness == 0.5
    assert hp_res.current_value == 3


@pytest.mark.parametrize('with_authoritative_state', [False, True])
def test_hitpoints_while_resettable_after_scout_zap(
    with_authoritative_state: bool,
) -> None:
    from lfdata.model.constants.tdf import LFPlayerState

    game = LFGame(game_id='hp_resettable_zap_test', game_type='SM5')
    game.entities = [
        GameEntity(
            game_id='hp_resettable_zap_test',
            entity_id='P1',
            desc='Cmd1',
            type='player',
            team_index=0,
            category=1,  # Commander (3 HP)
        ),
        GameEntity(
            game_id='hp_resettable_zap_test',
            entity_id='P2',
            desc='Scout2',
            type='player',
            team_index=1,
            category=3,  # Scout (shot_strength=1)
        ),
    ]
    game.teams = [
        GameTeam(
            game_id='hp_resettable_zap_test',
            team_index=0,
            desc='Fire',
            color_enum=11,
            color_desc='Fire',
            color_rgb='#FF0000',
        ),
        GameTeam(
            game_id='hp_resettable_zap_test',
            team_index=1,
            desc='Earth',
            color_enum=12,
            color_desc='Earth',
            color_rgb='#00FF00',
        ),
    ]
    game.events = [
        GameEvent(
            time=1000,
            event_type=SM5_EVENT_DOWNED_OPPONENT,
            actor_entity_id='P2',
            target_entity_id='P1',
        ),
        GameEvent(
            time=5500,
            event_type=SM5_EVENT_DAMAGED_OPPONENT,
            actor_entity_id='P2',
            target_entity_id='P1',
        ),
    ]
    if with_authoritative_state:
        game.state_history = [
            PlayerStateHistory(
                game_id='hp_resettable_zap_test',
                entity_id='P1',
                time=1000,
                state=LFPlayerState.DOWN,
            ),
            PlayerStateHistory(
                game_id='hp_resettable_zap_test',
                entity_id='P1',
                time=5000,
                state=LFPlayerState.RESETTABLE,
            ),
            PlayerStateHistory(
                game_id='hp_resettable_zap_test',
                entity_id='P1',
                time=9000,
                state=LFPlayerState.UP,
            ),
        ]

    hud = VisualElementGenerator(game=game, player_name='Cmd1')

    # Resettable before scout zap (5200ms) -> 3/3 dimmed
    els_before = hud.generate_at(5200)
    hp_before = next(el for el in els_before if el.icon == 'shields')
    assert hp_before.current_value == 3
    assert hp_before.max_value == 3
    assert hp_before.brightness == 0.5

    # Resettable after scout zap (6000ms) -> 2/3 AND still dimmed
    els_after = hud.generate_at(6000)
    hp_after = next(el for el in els_after if el.icon == 'shields')
    assert hp_after.current_value == 2
    assert hp_after.max_value == 3
    assert hp_after.brightness == 0.5

    # Scoreboard snapshot at 6000ms also reflects 2 HP and down/dimmed
    sb = next(el for el in els_after if el.element_type == 'scoreboard')
    assert sb.scoreboard_data is not None
    cmd_row = next(
        p
        for t in sb.scoreboard_data.teams
        for p in t.players
        if p.codename == 'Cmd1'
    )
    assert cmd_row.hp == 2
    assert cmd_row.is_down is True

    # Back up at 9500ms -> preserves 2/3 at full brightness
    els_up = hud.generate_at(9500)
    hp_up = next(el for el in els_up if el.icon == 'shields')
    assert hp_up.current_value == 2
    assert hp_up.max_value == 3
    assert hp_up.brightness == 1.0


def test_nuke_defense_and_prevention_important_events() -> None:
    from lfdata.model.gametypes.sm5_events import (
        SM5_EVENT_MISSILE_DOWN_OPPONENT,
        SM5_EVENT_MISSILE_DOWN_TEAM,
    )

    game = LFGame(game_id='nuke_def_test', game_type='SM5')
    game.duration = 90000
    game.teams = [
        GameTeam(
            game_id='nuke_def_test',
            team_index=0,
            desc='Fire',
            color_enum=11,
            color_desc='Fire',
            color_rgb='#FF5000',
        ),
        GameTeam(
            game_id='nuke_def_test',
            team_index=1,
            desc='Ice',
            color_enum=12,
            color_desc='Ice',
            color_rgb='#0050FF',
        ),
    ]
    game.entities = [
        GameEntity(
            game_id='nuke_def_test',
            entity_id='C1',
            desc='Alpha',
            type='player',
            team_index=0,
            category=1,
        ),
        GameEntity(
            game_id='nuke_def_test',
            entity_id='T1',
            desc='FireScout',
            type='player',
            team_index=0,
            category=3,
        ),
        GameEntity(
            game_id='nuke_def_test',
            entity_id='E1',
            desc='IceScout',
            type='player',
            team_index=1,
            category=3,
        ),
        GameEntity(
            game_id='nuke_def_test',
            entity_id='E2',
            desc='IceCmd',
            type='player',
            team_index=1,
            category=1,
        ),
        GameEntity(
            game_id='nuke_def_test',
            entity_id='E3',
            desc='IceHeavy',
            type='player',
            team_index=1,
            category=2,
        ),
    ]
    game.events = [
        # Nuke 1: canceled before detonation -> no defense message emitted
        GameEvent(
            time=1000,
            event_type=SM5_EVENT_ACTIVATE_NUKE,
            actor_entity_id='C1',
        ),
        GameEvent(
            time=2000,
            event_type=SM5_EVENT_DAMAGED_OPPONENT,
            actor_entity_id='E1',
            target_entity_id='C1',
        ),
        GameEvent(
            time=3000,
            event_type=SM5_EVENT_DOWNED_OPPONENT,
            actor_entity_id='C1',
            target_entity_id='E1',
        ),
        GameEvent(
            time=4000,
            event_type=SM5_EVENT_DOWNED_OPPONENT,
            actor_entity_id='E2',
            target_entity_id='C1',
        ),
        # Nuke 2: all three defense/prevention scenarios occur before detonate
        GameEvent(
            time=20000,
            event_type=SM5_EVENT_ACTIVATE_NUKE,
            actor_entity_id='C1',
        ),
        # Rule 1: C1 zapped by E1, C1 downs E1
        GameEvent(
            time=21000,
            event_type=SM5_EVENT_DAMAGED_OPPONENT,
            actor_entity_id='E1',
            target_entity_id='C1',
        ),
        GameEvent(
            time=22000,
            event_type=SM5_EVENT_DOWNED_OPPONENT,
            actor_entity_id='C1',
            target_entity_id='E1',
        ),
        # Rule 2: C1 zapped by E2, teammate T1 downs E2
        GameEvent(
            time=23000,
            event_type=SM5_EVENT_DAMAGED_OPPONENT,
            actor_entity_id='E2',
            target_entity_id='C1',
        ),
        GameEvent(
            time=24000,
            event_type=SM5_EVENT_DOWNED_OPPONENT,
            actor_entity_id='T1',
            target_entity_id='E2',
        ),
        # Rule 3: C1 zapped by E3, friendly teammate E2 missiles E3
        GameEvent(
            time=25000,
            event_type=SM5_EVENT_DAMAGED_OPPONENT,
            actor_entity_id='E3',
            target_entity_id='C1',
        ),
        GameEvent(
            time=26000,
            event_type=SM5_EVENT_MISSILE_DOWN_TEAM,
            actor_entity_id='E2',
            target_entity_id='E3',
        ),
        GameEvent(
            time=30000,
            event_type=SM5_EVENT_DETONATE_NUKE,
            actor_entity_id='C1',
        ),
        # Nuke 3: Commander downs attacker with a missile
        GameEvent(
            time=50000,
            event_type=SM5_EVENT_ACTIVATE_NUKE,
            actor_entity_id='C1',
        ),
        GameEvent(
            time=51000,
            event_type=SM5_EVENT_DAMAGED_OPPONENT,
            actor_entity_id='E2',
            target_entity_id='C1',
        ),
        GameEvent(
            time=52000,
            event_type=SM5_EVENT_MISSILE_DOWN_OPPONENT,
            actor_entity_id='C1',
            target_entity_id='E2',
        ),
        GameEvent(
            time=60000,
            event_type=SM5_EVENT_DETONATE_NUKE,
            actor_entity_id='C1',
        ),
    ]

    hud = VisualElementGenerator(
        game=game,
        player_name='Alpha',
        config={'elements': {'game_events': {'max_lines': 4}}},
        use_cache=False,
    )
    important = [ev for ev in hud.event_log if ev.is_important]
    descs_at_30k = [ev.desc for ev in important if ev.time == 30000]
    assert descs_at_30k == [
        'Alpha detonates nuke',
        'Commander Alpha defends nuke against IceScout',
        "FireScout defends Alpha's nuke against IceCmd",
        "IceCmd prevents IceHeavy from stopping Alpha's nuke",
    ]
    # Verify canceled nuke did not emit any defense message
    assert not any('defends' in ev.desc for ev in important if ev.time < 30000)

    # Verify HUD rendering at 31000ms exposes colored game_events lines
    els_31k = hud.generate_at(31000)
    rendered_by_text = {
        el.text: el
        for el in els_31k
        if el.element_type == 'text' and el.text is not None
    }
    assert 'Commander Alpha defends nuke against IceScout' in rendered_by_text
    assert "FireScout defends Alpha's nuke against IceCmd" in rendered_by_text
    assert (
        "IceCmd prevents IceHeavy from stopping Alpha's nuke"
        in rendered_by_text
    )
    assert rendered_by_text[
        "FireScout defends Alpha's nuke against IceCmd"
    ].text_segments == [
        ('FireScout', '#FF5000'),
        (' defends ', None),
        ('Alpha', '#FF5000'),
        ("'s nuke against ", None),
        ('IceCmd', '#0050FF'),
    ]

    descs_at_60k = [ev.desc for ev in important if ev.time == 60000]
    assert descs_at_60k == [
        'Alpha detonates nuke',
        'Commander Alpha defends nuke against IceCmd',
    ]

"""Unit tests for lflive.player_events and type 32 protocol emission."""

from lfdata.model.gametypes.laserball_events import (
    LASERBALL_EVENT_BLOCK,
    LASERBALL_EVENT_CLEAR,
    LASERBALL_EVENT_GOAL,
    LASERBALL_EVENT_PASS,
    LASERBALL_EVENT_STEAL,
)
from lflive.constants import DATA_TYPE_PLAYER_EVENT
from lflive.emitter import OutputEmitter
from lflive.laserball_event_handler import LaserballEventHandler
from lflive.player_events import format_hp_boxes, insert_zap_multiplier
from lflive.sm5_event_handler import SM5EventHandler
from lflive.state.game_state import LiveGameState
from lflive.state.player_state import LivePlayerState
from lflive.state.target_state import LiveTargetState
from lflive.state.team_state import LiveTeamState


def _make_sm5_setup() -> tuple[LiveGameState, OutputEmitter, SM5EventHandler]:
    """Creates a minimal two-team SM5 game state, emitter, and handler."""
    state = LiveGameState()
    state.teams[1] = LiveTeamState(
        team_id=1, name='Fire', color='red', rgb='#FF0000'
    )
    state.teams[2] = LiveTeamState(
        team_id=2, name='Ice', color='blue', rgb='#0000FF'
    )

    p1 = LivePlayerState(
        player_id=1,
        entity_id='#P1',
        name='Ace',
        team_id=1,
        role='Commander',
        lives=15,
        hitpoints=3,
    )
    p2 = LivePlayerState(
        player_id=2,
        entity_id='#P2',
        name='Tank',
        team_id=2,
        role='Heavy',
        lives=10,
        hitpoints=3,
    )
    p3 = LivePlayerState(
        player_id=3,
        entity_id='#P3',
        name='Doc',
        team_id=1,
        role='Medic',
        lives=20,
        hitpoints=1,
    )
    p4 = LivePlayerState(
        player_id=4,
        entity_id='#P4',
        name='Ammo',
        team_id=1,
        role='Ammo',
        lives=15,
        hitpoints=1,
    )
    for p in (p1, p2, p3, p4):
        state.players[p.player_id] = p
        state.players_by_entity[p.entity_id] = p

    b1 = LiveTargetState(
        target_id=1,
        entity_id='#B1',
        name='IceBase',
        rgb='#0000FF',
    )
    state.targets[1] = b1
    state.targets_by_entity['#B1'] = b1

    emitter = OutputEmitter()
    handler = SM5EventHandler(game_state=state, emitter=emitter)
    return state, emitter, handler


def _type32_events(emitter: OutputEmitter) -> list[tuple[int, int, int, str]]:
    """Parses emitted type 32 lines into (time_ms, pid, eid, msg)."""
    prefix = f'{DATA_TYPE_PLAYER_EVENT}\t'
    results: list[tuple[int, int, int, str]] = []
    for line in emitter.emitted_lines:
        if line.startswith(prefix):
            parts = line.split('\t', 4)
            results.append(
                (int(parts[1]), int(parts[2]), int(parts[3]), parts[4])
            )
    return results


def test_insert_zap_multiplier_and_hp_boxes() -> None:
    """Helpers insert zap multipliers and format colored HP boxes."""
    assert (
        insert_zap_multiplier(text='Zapped Tank', count=2) == 'Zapped x2 Tank'
    )
    assert (
        insert_zap_multiplier(text='FRIENDLY zap Doc', count=3)
        == 'FRIENDLY zap x3 Doc'
    )
    assert (
        format_hp_boxes(hp=2, max_hp=3, rgb='#0000FF')
        == '<font color="#0000FF">■■□</font>'
    )


def test_sm5_zap_bundling_hp_boxes_double_and_medic_hit() -> None:
    """Consecutive zaps bundle with x2/x3, HP boxes, Reset, Double, Medic."""
    state, emitter, handler = _make_sm5_setup()

    # First hit on Heavy by Commander (shot_strength=2: 3 -> 1 HP)
    handler.handle_event(time_ms=1000, code='0205', varies=['#P1', '#P2'])
    # Second consecutive hit downs Heavy (1 -> 0 HP)
    handler.handle_event(time_ms=1300, code='0206', varies=['#P1', '#P2'])

    evs = _type32_events(emitter)
    assert len(evs) == 4
    # First hit: actor (pid=1) and target (pid=2) get distinct event IDs
    assert evs[0][1] == 1
    assert '■□□' in evs[0][3]
    assert 'Zapped' in evs[0][3]
    assert evs[1][1] == 2
    assert 'Zapped by' in evs[1][3]
    # Second hit: bundled into same event IDs with x2
    assert evs[2][1] == 1 and evs[2][2] == evs[0][2]
    assert '□□□' in evs[2][3]
    assert 'Zapped x2' in evs[2][3]
    assert evs[3][1] == 2 and evs[3][2] == evs[1][2]
    assert 'Zapped x2 by' in evs[3][3]

    # Resettable and Medic hit labels
    emitter.clear()
    medic = state.players[3]
    medic.state = 2
    handler.handle_event(time_ms=2000, code='0206', varies=['#P1', '#P3'])
    evs = _type32_events(emitter)
    assert '(Reset)' in evs[0][3]
    assert '(MEDIC HIT)' in evs[0][3]
    assert '(Reset)' in evs[1][3]
    assert '(MEDIC HIT)' not in evs[1][3]

    # Double down within 1000ms
    emitter.clear()
    tank = state.players[2]
    tank.state = 0
    tank.hitpoints = 1
    handler.handle_event(time_ms=5000, code='0206', varies=['#P1', '#P2'])
    tank.state = 0
    tank.hitpoints = 1
    handler.handle_event(time_ms=5500, code='0206', varies=['#P1', '#P2'])
    evs = _type32_events(emitter)
    assert '(Double)' in evs[2][3]
    assert '(Double)' in evs[3][3]


def test_sm5_base_zap_bundling() -> None:
    """Base zaps bundle within 8s and stop bundling after Destroyed base."""
    _, emitter, handler = _make_sm5_setup()
    handler.handle_event(time_ms=1000, code='0203', varies=['#P1', '#B1'])
    handler.handle_event(time_ms=3000, code='0203', varies=['#P1', '#B1'])
    handler.handle_event(time_ms=5000, code='0204', varies=['#P1', '#B1'])
    handler.handle_event(time_ms=6000, code='0203', varies=['#P1', '#B1'])

    evs = _type32_events(emitter)
    assert len(evs) == 4
    eid1 = evs[0][2]
    assert 'Zapped base' in evs[0][3]
    assert evs[1][2] == eid1 and '2x Zapped base' in evs[1][3]
    assert evs[2][2] == eid1 and 'Destroyed base' in evs[2][3]
    assert evs[3][2] != eid1 and 'Zapped base' in evs[3][3]


def test_sm5_missile_lock_followup() -> None:
    """Missile lock events are updated in-place by hit or miss outcome."""
    _, emitter, handler = _make_sm5_setup()
    handler.handle_event(time_ms=1000, code='0300', varies=['#P1', '#P2'])
    handler.handle_event(time_ms=1800, code='0306', varies=['#P1', '#P2'])

    evs = _type32_events(emitter)
    assert len(evs) == 4
    assert evs[0][1] == 1 and 'Locking' in evs[0][3]
    assert evs[1][1] == 2 and 'Locked by' in evs[1][3]
    assert evs[2][2] == evs[0][2] and 'Missiled' in evs[2][3]
    assert evs[3][2] == evs[1][2] and 'Missiled by' in evs[3][3]

    # Miss after lock (0304 = SM5_EVENT_MISSILE_MISS)
    emitter.clear()
    handler.handle_event(time_ms=3000, code='0300', varies=['#P1', '#P2'])
    handler.handle_event(time_ms=3800, code='0304', varies=['#P1'])
    evs = _type32_events(emitter)
    assert len(evs) == 4
    assert evs[2][2] == evs[0][2] and evs[2][3] == 'Missile MISSES'
    assert evs[3][2] == evs[1][2] and 'MISSES' in evs[3][3]


def test_sm5_resupply_and_double_resupply() -> None:
    """Single and double resupplies update both receiver and givers."""
    _, emitter, handler = _make_sm5_setup()
    handler.handle_event(time_ms=1000, code='0500', varies=['#P4', '#P1'])
    handler.handle_event(time_ms=1500, code='0502', varies=['#P3', '#P1'])

    evs = _type32_events(emitter)
    # Event 0: P1 rx shots; Event 1: P4 tx shots
    # Event 2: P1 rx double-resupply (same eid as Event 0)
    # Event 3: P4 tx upgraded to DOUBLE (same eid as Event 1)
    # Event 4: P3 tx DOUBLE lives
    assert len(evs) == 5
    assert evs[0][1] == 1 and 'Resupplied shots by' in evs[0][3]
    assert evs[1][1] == 4 and 'Resupplied shots for' in evs[1][3]
    assert evs[2][1] == 1 and evs[2][2] == evs[0][2]
    assert 'Double-resupply by' in evs[2][3]
    assert evs[3][1] == 4 and evs[3][2] == evs[1][2]
    assert 'DOUBLE resupplied shots for' in evs[3][3]
    assert evs[4][1] == 3 and 'DOUBLE resupplied lives for' in evs[4][3]


def test_sm5_boost_grace_period_penalty_and_rapid_fire() -> None:
    """Boosts respect 700ms down grace period; penalty/rapid fire emit."""
    state, emitter, handler = _make_sm5_setup()
    # P3 is down at t=1000, P4 is up
    state.players[3].state = 3
    state.players[3].down_start_time_ms = 1000
    # Boost at t=1500 (within 700ms grace) -> P4 and P3 both get boosted
    handler.handle_event(time_ms=1500, code='0510', varies=['#P1'])
    evs = _type32_events(emitter)
    pids = {e[1] for e in evs}
    assert pids == {1, 3, 4}
    assert any(e[1] == 1 and e[3] == 'Ammo-boosted team' for e in evs)
    assert any(e[1] == 3 and 'Shot-boosted by' in e[3] for e in evs)

    # Boost at t=2000 (past 700ms grace) -> P3 excluded
    emitter.clear()
    handler.handle_event(time_ms=2000, code='0512', varies=['#P1'])
    evs = _type32_events(emitter)
    assert {e[1] for e in evs} == {1, 4}

    # Penalty and Rapid Fire
    emitter.clear()
    handler.handle_event(time_ms=3000, code='0600', varies=['#P1'])
    handler.handle_event(time_ms=3500, code='0400', varies=['#P1'])
    evs = _type32_events(emitter)
    assert [e[3] for e in evs] == ['Received a penalty', 'Activated rapid fire']


def test_laserball_player_events() -> None:
    """Laserball block, steal, pass, goal, and clear emit type 32 events."""
    state = LiveGameState(game_type='Laserball')
    state.teams[1] = LiveTeamState(
        team_id=1, name='Fire', color='red', rgb='#FF0000'
    )
    state.teams[2] = LiveTeamState(
        team_id=2, name='Ice', color='blue', rgb='#0000FF'
    )
    p1 = LivePlayerState(player_id=1, entity_id='#P1', name='Ace', team_id=1)
    p2 = LivePlayerState(player_id=2, entity_id='#P2', name='Jet', team_id=2)
    p3 = LivePlayerState(player_id=3, entity_id='#P3', name='Sky', team_id=1)
    for p in (p1, p2, p3):
        state.players[p.player_id] = p
        state.players_by_entity[p.entity_id] = p

    emitter = OutputEmitter()
    handler = LaserballEventHandler(game_state=state, emitter=emitter)

    handler.handle_event(
        time_ms=1000, code=LASERBALL_EVENT_BLOCK, varies=['#P1', '#P2']
    )
    handler.handle_event(
        time_ms=2000, code=LASERBALL_EVENT_STEAL, varies=['#P2', '#P1']
    )
    handler.handle_event(
        time_ms=3000, code=LASERBALL_EVENT_PASS, varies=['#P1', '#P3']
    )
    handler.handle_event(
        time_ms=4000, code=LASERBALL_EVENT_GOAL, varies=['#P3']
    )
    handler.handle_event(
        time_ms=5000, code=LASERBALL_EVENT_CLEAR, varies=['#P1', '#P3']
    )

    evs = _type32_events(emitter)
    msgs = [(e[1], e[3]) for e in evs]
    assert any(pid == 1 and 'Blocked ' in m for pid, m in msgs)
    assert any(pid == 2 and 'Blocked by ' in m for pid, m in msgs)
    assert any(pid == 2 and 'Stole ball from ' in m for pid, m in msgs)
    assert any(pid == 1 and 'Ball stolen by ' in m for pid, m in msgs)
    assert any(pid == 1 and 'Passed ball to ' in m for pid, m in msgs)
    assert any(pid == 3 and 'Ball passed by ' in m for pid, m in msgs)
    assert (3, 'SCORED A GOAL') in msgs
    assert any(pid == 1 and 'Cleared ball to ' in m for pid, m in msgs)
    assert any(pid == 3 and 'Cleared ball by ' in m for pid, m in msgs)

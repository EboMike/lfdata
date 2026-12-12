from lflive.constants import DATA_TYPE_IMPORTANT_EVENT
from lflive.emitter import OutputEmitter
from lflive.important_events import (
    emit_player_life_important_events,
    lookup_role_stats,
)
from lflive.state.game_state import LiveGameState


def test_lookup_role_stats() -> None:
    medic = lookup_role_stats(role_name='MEDIC')
    assert medic is not None
    assert medic.max_lives == 20
    assert medic.medic_lives_gain == 0

    cmd = lookup_role_stats(role_name=' commander ')
    assert cmd is not None
    assert cmd.medic_lives_gain == 4

    assert lookup_role_stats(role_name='unknown') is None


def test_emit_player_life_important_events_medic_and_elimination() -> None:
    state = LiveGameState(game_type='SM5')
    state.add_team(team_id=1, name='Fire', color='Red', rgb='#ff0000')
    medic = state.add_player(
        player_id=1,
        entity_id='#M1',
        name='Doc',
        team_id=1,
        role='medic',
    )
    scout = state.add_player(
        player_id=2,
        entity_id='#S1',
        name='Zippy',
        team_id=1,
        role='scout',
    )
    emitter = OutputEmitter()

    # Medic crosses 15 lives (16 -> 13 from nuke)
    emit_player_life_important_events(
        emitter=emitter,
        game_state=state,
        player=medic,
        prev_lives=16,
        new_lives=13,
        time_ms=10000,
    )
    assert (
        f'{DATA_TYPE_IMPORTANT_EVENT}\t10000\t1\t'
        'Medic <font color="#ff0000">Doc</font> has 13 lives left'
    ) in emitter.emitted_lines

    # Non-medic does not emit 5-life milestone
    emit_player_life_important_events(
        emitter=emitter,
        game_state=state,
        player=scout,
        prev_lives=6,
        new_lives=5,
        time_ms=11000,
    )
    assert len(emitter.emitted_lines) == 1

    # Elimination emits "<role> <name> eliminated" when role is present
    emit_player_life_important_events(
        emitter=emitter,
        game_state=state,
        player=medic,
        prev_lives=2,
        new_lives=0,
        time_ms=20000,
    )
    assert (
        f'{DATA_TYPE_IMPORTANT_EVENT}\t20000\t2\t'
        'Medic <font color="#ff0000">Doc</font> eliminated'
    ) in emitter.emitted_lines

    # Elimination without a role omits the role prefix
    no_role = state.add_player(3, '#P3', 'Anon', 1, '')
    emit_player_life_important_events(
        emitter=emitter,
        game_state=state,
        player=no_role,
        prev_lives=1,
        new_lives=0,
        time_ms=20500,
    )
    assert (
        f'{DATA_TYPE_IMPORTANT_EVENT}\t20500\t3\t'
        '<font color="#ff0000">Anon</font> eliminated'
    ) in emitter.emitted_lines

    # Safe with None emitter
    emit_player_life_important_events(
        emitter=None,
        game_state=state,
        player=medic,
        prev_lives=1,
        new_lives=0,
        time_ms=21000,
    )

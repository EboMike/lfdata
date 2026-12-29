from lfdata.model.gametypes.sm5_events import (
    SM5_EVENT_ACTIVATE_NUKE,
    SM5_EVENT_ACTIVATE_RAPID_FIRE,
    SM5_EVENT_AMMO_BOOST,
    SM5_EVENT_BASE_AWARDED,
    SM5_EVENT_CLAIM_BEACON,
    SM5_EVENT_DAMAGED_OPPONENT,
    SM5_EVENT_DAMAGED_TEAM,
    SM5_EVENT_DEACTIVATE_RAPID_FIRE,
    SM5_EVENT_DESTROY_BASE,
    SM5_EVENT_DETONATE_NUKE,
    SM5_EVENT_DOWNED_OPPONENT,
    SM5_EVENT_DOWNED_TEAM,
    SM5_EVENT_HIT_BASE,
    SM5_EVENT_LIFE_BOOST,
    SM5_EVENT_MISS,
    SM5_EVENT_MISSILE_BASE_DAMAGE,
    SM5_EVENT_MISSILE_BASE_DESTROY,
    SM5_EVENT_MISSILE_DAMAGE_OPPONENT,
    SM5_EVENT_MISSILE_DAMAGE_TEAM,
    SM5_EVENT_MISSILE_DOWN_OPPONENT,
    SM5_EVENT_MISSILE_DOWN_TEAM,
    SM5_EVENT_MISSILE_MISS,
    SM5_EVENT_PENALTY,
    SM5_EVENT_RESUPPLY_AMMO,
    SM5_EVENT_RESUPPLY_LIVES,
    SM5_EVENT_SHOT_EMPTY,
    SM5_EVENT_WARBOT_ZAP,
)
from lflive.constants import (
    DATA_TYPE_BASE_CAPTURED,
    DATA_TYPE_IMPORTANT_EVENT,
    DATA_TYPE_MEDIC_HITS,
    DATA_TYPE_NUKES_ACTIVATED,
    DATA_TYPE_NUKES_DETONATED,
    DATA_TYPE_PLAYER_HITPOINTS,
    DATA_TYPE_PLAYER_LIVES,
    DATA_TYPE_PLAYER_MISSILES,
    DATA_TYPE_PLAYER_SCORE,
    DATA_TYPE_PLAYER_SHOTS,
    DATA_TYPE_PLAYER_SPECIAL_POINTS,
    DATA_TYPE_PLAYER_STATE,
    DATA_TYPE_RAPID_FIRE_STATE,
    DATA_TYPE_TEAM_SCORE,
)
from lflive.emitter import OutputEmitter
from lflive.sm5_event_handler import SM5EventHandler
from lflive.state.game_state import LiveGameState


def test_sm5_event_handler_powers_and_bases() -> None:
    state = LiveGameState(game_type='SM5')
    state.add_team(team_id=1, name='Red', color='Red', rgb='#ff0000')
    state.add_target(
        target_id=1, entity_id='#T1', name='Red Base', rgb='#ff0000'
    )
    p1 = state.add_player(
        player_id=1,
        entity_id='#P1',
        name='Ace',
        team_id=1,
        role='commander',
    )
    p1.special_points = 40

    emitter = OutputEmitter()
    handler = SM5EventHandler(game_state=state, emitter=emitter)

    assert handler._colored_player(p1) == '<font color="#ff0000">Ace</font>'
    assert handler._colored_player(None) == 'Unknown'
    assert (
        handler._colored_target(state.targets[1])
        == '<font color="#ff0000">Red Base</font>'
    )
    assert handler._colored_target(None) == 'base'

    # Rapid fire costs 15 SP (40 -> 25)
    handler.handle_event(10000, SM5_EVENT_ACTIVATE_RAPID_FIRE, ['#P1'])
    assert p1.rapid_fire is True
    assert p1.special_points == 25
    assert f'{DATA_TYPE_RAPID_FIRE_STATE}\t10000\t1\t1' in emitter.emitted_lines
    assert (
        f'{DATA_TYPE_PLAYER_SPECIAL_POINTS}\t10000\t1\t25'
        in emitter.emitted_lines
    )

    handler.handle_event(20000, SM5_EVENT_DEACTIVATE_RAPID_FIRE, ['#P1'])
    assert p1.rapid_fire is False
    assert f'{DATA_TYPE_RAPID_FIRE_STATE}\t20000\t1\t0' in emitter.emitted_lines

    # Nuke
    handler.handle_event(30000, SM5_EVENT_ACTIVATE_NUKE, ['#P1'])
    assert p1.special_points == 5
    assert (
        f'{DATA_TYPE_PLAYER_SPECIAL_POINTS}\t30000\t1\t5'
        in emitter.emitted_lines
    )
    assert any(
        ev.startswith(f'{DATA_TYPE_IMPORTANT_EVENT}\t30000')
        for ev in emitter.emitted_lines
    )

    handler.handle_event(34000, SM5_EVENT_DETONATE_NUKE, ['#P1'])
    assert p1.score == 500
    assert state.teams[1].score == 500
    assert f'{DATA_TYPE_PLAYER_SCORE}\t34000\t1\t500' in emitter.emitted_lines
    assert f'{DATA_TYPE_TEAM_SCORE}\t34000\t1\t500' in emitter.emitted_lines

    # Base hit & destruction
    handler.handle_event(40000, SM5_EVENT_HIT_BASE, ['#P1', '#T1'])
    assert any(
        'zaps <font color="#ff0000">Red Base</font>' in ev
        for ev in emitter.emitted_lines
    )

    handler.handle_event(45000, SM5_EVENT_DESTROY_BASE, ['#P1', '#T1'])
    assert p1.score == 1501
    assert p1.special_points == 10
    assert f'{DATA_TYPE_BASE_CAPTURED}\t45000\t1\t1' in emitter.emitted_lines

    handler.handle_event(50000, SM5_EVENT_MISSILE_BASE_DAMAGE, ['#P1', '#T1'])
    assert any(
        'missiles <font color="#ff0000">Red Base</font>' in ev
        for ev in emitter.emitted_lines
    )

    handler.handle_event(55000, SM5_EVENT_MISSILE_BASE_DESTROY, ['#P1', '#T1'])
    assert p1.score == 2502
    assert f'{DATA_TYPE_BASE_CAPTURED}\t55000\t1\t1' in emitter.emitted_lines


def test_sm5_event_handler_combat() -> None:
    state = LiveGameState(game_type='SM5')
    state.add_team(team_id=1, name='Red', color='Red', rgb='#ff0000')
    state.add_team(team_id=2, name='Blue', color='Blue', rgb='#0000ff')
    state.add_player(
        player_id=1, entity_id='#P1', name='Ace', team_id=1, role='commander'
    )
    state.add_player(
        player_id=2, entity_id='#P2', name='Boba', team_id=2, role='scout'
    )

    emitter = OutputEmitter()
    handler = SM5EventHandler(game_state=state, emitter=emitter)

    codes = [
        (SM5_EVENT_DAMAGED_OPPONENT, 'zaps'),
        (SM5_EVENT_DOWNED_OPPONENT, 'downs'),
        (SM5_EVENT_DAMAGED_TEAM, 'zaps teammate'),
        (SM5_EVENT_DOWNED_TEAM, 'downs teammate'),
        (SM5_EVENT_MISSILE_DAMAGE_OPPONENT, 'missiles'),
        (SM5_EVENT_MISSILE_DOWN_OPPONENT, 'downs'),
        (SM5_EVENT_MISSILE_DAMAGE_TEAM, 'missiles teammate'),
        (SM5_EVENT_MISSILE_DOWN_TEAM, 'downs teammate'),
        (SM5_EVENT_RESUPPLY_AMMO, 'resupplies ammo to'),
        (SM5_EVENT_RESUPPLY_LIVES, 'resupplies lives to'),
        (SM5_EVENT_PENALTY, 'gets a penalty'),
    ]

    for idx, (code, kw) in enumerate(codes):
        t_ms = 60000 + idx * 1000
        handler.handle_event(
            t_ms, code, ['#P1', '#P2'] if code != SM5_EVENT_PENALTY else ['#P1']
        )
        assert any(kw in ev for ev in emitter.emitted_lines)


def test_sm5_event_handler_three_part_varies() -> None:
    state = LiveGameState(game_type='SM5')
    state.add_team(team_id=1, name='Red', color='Red', rgb='#ff0000')
    state.add_team(team_id=2, name='Blue', color='Blue', rgb='#0000ff')
    state.add_target(
        target_id=1, entity_id='@66', name='Red Base', rgb='#ff0000'
    )
    state.add_player(
        player_id=1, entity_id='#P1', name='Ace', team_id=1, role='commander'
    )
    state.add_player(
        player_id=2, entity_id='#P2', name='Boba', team_id=2, role='scout'
    )

    emitter = OutputEmitter()
    handler = SM5EventHandler(game_state=state, emitter=emitter)

    # Standard TDF 3-part combat event: [actor, action_text, target]
    handler.handle_event(
        1000, SM5_EVENT_DAMAGED_OPPONENT, ['#P1', ' zaps ', '#P2']
    )
    assert any(
        (
            '<font color="#ff0000">Ace</font> zaps '
            '<font color="#0000ff">Boba</font>'
        )
        in ev
        for ev in emitter.emitted_lines
    )
    assert not any('Unknown' in ev for ev in emitter.emitted_lines)

    # Standard TDF 3-part base event: [actor, action_text, target]
    handler.handle_event(
        2000, SM5_EVENT_DESTROY_BASE, ['#P1', ' destroys ', '@66']
    )
    assert any(
        (
            '<font color="#ff0000">Ace</font> destroys '
            '<font color="#ff0000">Red Base</font>'
        )
        in ev
        for ev in emitter.emitted_lines
    )


def test_sm5_event_handler_with_ranking_manager() -> None:
    from lflive.constants import (
        DATA_TYPE_PLAYER_RANKING,
        DATA_TYPE_TEAM_RANKING,
    )
    from lflive.ranking_manager import RankingManager

    state = LiveGameState(game_type='SM5')
    state.add_team(team_id=1, name='Red', color='Red', rgb='#ff0000')
    state.add_team(team_id=2, name='Blue', color='Blue', rgb='#0000ff')
    state.add_player(1, '#P1', 'Ace', 1, 'commander')
    state.add_player(2, '#P2', 'Bravo', 2, 'scout')

    emitter = OutputEmitter()
    ranking_mgr = RankingManager(game_state=state, emitter=emitter)
    handler = SM5EventHandler(
        game_state=state, emitter=emitter, ranking_manager=ranking_mgr
    )

    handler.handle_event(1000, SM5_EVENT_DETONATE_NUKE, ['#P1'])
    assert f'{DATA_TYPE_PLAYER_RANKING}\t1000\t1\t1' in emitter.emitted_lines
    assert f'{DATA_TYPE_PLAYER_RANKING}\t1000\t2\t2' in emitter.emitted_lines
    assert f'{DATA_TYPE_TEAM_RANKING}\t1000\t1,2' in emitter.emitted_lines


def test_nuke_events_sequential_id_and_replacement() -> None:
    state = LiveGameState(game_type='SM5')
    state.add_team(team_id=1, name='Red', color='Red', rgb='#ff0000')
    state.add_player(1, '#P1', 'Ace', 1, 'commander')
    p1 = state.players[1]
    p1.special_points = 25

    emitter = OutputEmitter()
    handler = SM5EventHandler(game_state=state, emitter=emitter)

    handler.handle_event(10000, SM5_EVENT_ACTIVATE_NUKE, ['#P1'])
    act_lines = [
        line
        for line in emitter.emitted_lines
        if line.startswith(f'{DATA_TYPE_IMPORTANT_EVENT}\t10000')
    ]
    assert len(act_lines) == 1
    assert act_lines[0] == (
        f'{DATA_TYPE_IMPORTANT_EVENT}\t10000\t1\t'
        '<font color="#ff0000">Ace</font> activates nuke'
    )

    handler.handle_event(14000, SM5_EVENT_DETONATE_NUKE, ['#P1'])
    det_lines = [
        line
        for line in emitter.emitted_lines
        if line.startswith(f'{DATA_TYPE_IMPORTANT_EVENT}\t14000')
    ]
    assert len(det_lines) == 1
    # Sequential ID 1 reused for the detonation replacement message
    assert det_lines[0] == (
        f'{DATA_TYPE_IMPORTANT_EVENT}\t14000\t1\t'
        '<font color="#ff0000">Ace</font> detonates nuke'
    )

    # Next activation receives sequential ID 2
    p1.special_points = 20
    handler.handle_event(20000, SM5_EVENT_ACTIVATE_NUKE, ['#P1'])
    act_lines_2 = [
        line
        for line in emitter.emitted_lines
        if line.startswith(f'{DATA_TYPE_IMPORTANT_EVENT}\t20000')
    ]
    assert len(act_lines_2) == 1
    assert act_lines_2[0] == (
        f'{DATA_TYPE_IMPORTANT_EVENT}\t20000\t2\t'
        '<font color="#ff0000">Ace</font> activates nuke'
    )


def test_nuke_canceled_on_down_reuses_sequential_id() -> None:
    state = LiveGameState(game_type='SM5')
    state.add_team(team_id=1, name='Red', color='Red', rgb='#ff0000')
    state.add_team(team_id=2, name='Blue', color='Blue', rgb='#0000ff')
    state.add_player(1, '#P1', 'Ace', 1, 'commander')
    state.add_player(2, '#P2', 'Bravo', 2, 'scout')
    state.players[1].special_points = 20

    emitter = OutputEmitter()
    handler = SM5EventHandler(game_state=state, emitter=emitter)

    handler.handle_event(10000, SM5_EVENT_ACTIVATE_NUKE, ['#P1'])
    assert (
        f'{DATA_TYPE_IMPORTANT_EVENT}\t10000\t1\t'
        '<font color="#ff0000">Ace</font> activates nuke'
    ) in emitter.emitted_lines

    # Bravo downs Ace while nuke is active
    handler.handle_event(
        13000,
        SM5_EVENT_DOWNED_OPPONENT,
        ['#P2', 'downs', '#P1'],
    )
    assert (
        f'{DATA_TYPE_IMPORTANT_EVENT}\t13000\t1\t'
        '<font color="#ff0000">Ace</font>\'s nuke canceled by '
        '<font color="#0000ff">Bravo</font>'
    ) in emitter.emitted_lines


def test_nuke_canceled_by_enemy_nuke() -> None:
    state = LiveGameState(game_type='SM5')
    state.add_team(team_id=1, name='Red', color='Red', rgb='#ff0000')
    state.add_team(team_id=2, name='Blue', color='Blue', rgb='#0000ff')
    state.add_player(1, '#P1', 'Ace', 1, 'commander')
    state.add_player(2, '#P2', 'Bravo', 2, 'commander')
    state.players[1].special_points = 20
    state.players[2].special_points = 20

    emitter = OutputEmitter()
    handler = SM5EventHandler(game_state=state, emitter=emitter)

    # Ace activates nuke (ID 1)
    handler.handle_event(10000, SM5_EVENT_ACTIVATE_NUKE, ['#P1'])
    # Bravo activates nuke (ID 2)
    handler.handle_event(11000, SM5_EVENT_ACTIVATE_NUKE, ['#P2'])

    # Ace detonates nuke at 14000
    handler.handle_event(14000, SM5_EVENT_DETONATE_NUKE, ['#P1'])

    # Ace's detonation replaces ID 1
    assert (
        f'{DATA_TYPE_IMPORTANT_EVENT}\t14000\t1\t'
        '<font color="#ff0000">Ace</font> detonates nuke'
    ) in emitter.emitted_lines
    # Bravo's in-flight nuke replaced with cancel under ID 2
    assert (
        f'{DATA_TYPE_IMPORTANT_EVENT}\t14000\t2\t'
        '<font color="#0000ff">Bravo</font>\'s nuke canceled by enemy nuke'
    ) in emitter.emitted_lines


def test_sm5_event_handler_reset() -> None:
    state = LiveGameState(game_type='SM5')
    handler = SM5EventHandler(game_state=state)
    handler._next_event_id_counter = 10
    handler._active_nuke_event_ids[1] = 5
    handler.reset()
    assert handler._next_event_id_counter == 1
    assert len(handler._active_nuke_event_ids) == 0


def test_sm5_event_handler_new_computed_stats() -> None:
    state = LiveGameState(game_type='SM5')
    state.add_team(team_id=1, name='Fire', color='Red', rgb='#ff0000')
    state.add_team(team_id=2, name='Ice', color='Blue', rgb='#0000ff')

    p1 = state.add_player(1, '#P1', 'Ace', 1, 'commander')
    p1.special_points = 20
    p1.shots = 30
    p1.missiles = 5

    med_friendly = state.add_player(2, '#M1', 'Doc1', 1, 'medic')
    med_friendly.lives = 10

    med_enemy = state.add_player(3, '#M2', 'Doc2', 2, 'medic')
    med_enemy.lives = 5

    emitter = OutputEmitter()
    handler = SM5EventHandler(game_state=state, emitter=emitter)

    # 1. Zap enemy medic -> hit=True, enemy medic hit
    handler.handle_event(1000, SM5_EVENT_DAMAGED_OPPONENT, ['#P1', '#M2'])
    assert p1.shots_fired == 1
    assert p1.shots_hit == 1
    assert p1.get_accuracy_string() == '100.0%'
    assert p1.enemy_medic_hits == 1
    assert p1.get_formatted_medic_hits() == '1'
    assert (
        f'{DATA_TYPE_PLAYER_SHOTS}\t1000\t1\t29\t1\t1\t100.0%'
        in emitter.emitted_lines
    )
    assert f'{DATA_TYPE_MEDIC_HITS}\t1000\t1\t1' in emitter.emitted_lines

    # 2. Missed zap
    handler.handle_event(2000, SM5_EVENT_MISS, ['#P1'])
    assert p1.shots_fired == 2
    assert p1.shots_hit == 1
    assert p1.get_accuracy_string() == '50.0%'
    assert (
        f'{DATA_TYPE_PLAYER_SHOTS}\t2000\t1\t28\t2\t1\t50.0%'
        in emitter.emitted_lines
    )

    # 3. Zap friendly medic -> own medic hit
    handler.handle_event(3000, SM5_EVENT_DAMAGED_TEAM, ['#P1', '#M1'])
    assert p1.own_medic_hits == 1
    assert p1.get_formatted_medic_hits() == '1/-1'
    assert f'{DATA_TYPE_MEDIC_HITS}\t3000\t1\t1/-1' in emitter.emitted_lines

    # 4. Missile enemy medic with 1 life left -> increases enemy medic hits by 1
    med_enemy.lives = 1
    handler.handle_event(4000, SM5_EVENT_MISSILE_DOWN_OPPONENT, ['#P1', '#M2'])
    assert p1.missiles_fired == 1
    assert p1.missiles_landed == 1
    assert p1.enemy_medic_hits == 2
    assert p1.get_formatted_medic_hits() == '2/-1'
    assert (
        f'{DATA_TYPE_PLAYER_MISSILES}\t4000\t1\t5\t1\t1'
        in emitter.emitted_lines
    )
    assert f'{DATA_TYPE_MEDIC_HITS}\t4000\t1\t2/-1' in emitter.emitted_lines

    # 5. Missed missile
    handler.handle_event(5000, SM5_EVENT_MISSILE_MISS, ['#P1'])
    assert p1.missiles_fired == 2
    assert p1.missiles_landed == 1
    assert (
        f'{DATA_TYPE_PLAYER_MISSILES}\t5000\t1\t5\t2\t1'
        in emitter.emitted_lines
    )

    # 6. Activate and detonate nuke
    med_enemy.lives = 4
    handler.handle_event(6000, SM5_EVENT_ACTIVATE_NUKE, ['#P1'])
    assert p1.nukes_activated == 1
    assert f'{DATA_TYPE_NUKES_ACTIVATED}\t6000\t1\t1' in emitter.emitted_lines

    handler.handle_event(7000, SM5_EVENT_DETONATE_NUKE, ['#P1'])
    assert p1.nukes_detonated == 1
    assert p1.medic_nukes == 3  # min(3, 4 lives)
    assert p1.get_formatted_medic_hits() == '2/3/-1'
    assert f'{DATA_TYPE_NUKES_DETONATED}\t7000\t1\t1' in emitter.emitted_lines
    assert f'{DATA_TYPE_MEDIC_HITS}\t7000\t1\t2/3/-1' in emitter.emitted_lines


def test_commander_nuke_milestones_and_sp_rules() -> None:
    state = LiveGameState(game_type='SM5')
    state.add_team(team_id=1, name='Fire', color='Red', rgb='#ff0000')
    state.add_team(team_id=2, name='Ice', color='Blue', rgb='#0000ff')
    state.add_target(target_id=1, entity_id='#B1', name='Base', rgb='#0000ff')

    cmd = state.add_player(1, '#C1', 'Cmd', 1, 'commander')
    scout = state.add_player(2, '#S1', 'Sct', 1, 'scout')
    heavy = state.add_player(3, '#H1', 'Hvy', 1, 'heavy')
    state.add_player(4, '#E1', 'Enm', 2, 'scout')
    cmd.special_points = 18

    emitter = OutputEmitter()
    handler = SM5EventHandler(game_state=state, emitter=emitter)

    # Zap enemy adds 1 SP (18 -> 19), no milestone yet
    handler.handle_event(1000, SM5_EVENT_DAMAGED_OPPONENT, ['#C1', '#E1'])
    assert cmd.special_points == 19
    assert not any(
        ev.startswith(f'{DATA_TYPE_IMPORTANT_EVENT}\t1000')
        for ev in emitter.emitted_lines
    )

    # Missile enemy adds 2 SP (19 -> 21), crosses 20 -> "<name> has a nuke"
    handler.handle_event(2000, SM5_EVENT_MISSILE_DOWN_OPPONENT, ['#C1', '#E1'])
    assert cmd.special_points == 21
    assert (
        f'{DATA_TYPE_IMPORTANT_EVENT}\t2000\t1\t'
        '<font color="#ff0000">Cmd</font> has a nuke'
    ) in emitter.emitted_lines

    # Base destroy reaches 40 (36 + 5 -> 41) -> "<name> has 2 nukes"
    cmd.special_points = 36
    handler.handle_event(3000, SM5_EVENT_DESTROY_BASE, ['#C1', '#B1'])
    assert cmd.special_points == 41
    assert (
        f'{DATA_TYPE_IMPORTANT_EVENT}\t3000\t2\t'
        '<font color="#ff0000">Cmd</font> has 2 nukes'
    ) in emitter.emitted_lines

    # Ammo boost costs 15 SP; life boost costs 10 SP
    handler.handle_event(4000, SM5_EVENT_AMMO_BOOST, ['#C1'])
    assert cmd.special_points == 26
    handler.handle_event(5000, SM5_EVENT_LIFE_BOOST, ['#C1'])
    assert cmd.special_points == 16

    # Heavy does not gain SP; Scout does not gain SP during rapid fire
    handler.handle_event(6000, SM5_EVENT_DAMAGED_OPPONENT, ['#H1', '#E1'])
    assert heavy.special_points == 0
    scout.rapid_fire = True
    handler.handle_event(7000, SM5_EVENT_DAMAGED_OPPONENT, ['#S1', '#E1'])
    assert scout.special_points == 0


def test_nuke_cancels_on_resup_penalty_and_mission_end() -> None:
    state = LiveGameState(game_type='SM5')
    state.add_team(team_id=1, name='Fire', color='Red', rgb='#ff0000')
    cmd = state.add_player(1, '#C1', 'Cmd', 1, 'commander')
    state.add_player(2, '#A1', 'AmmoGuy', 1, 'ammo')
    cmd.special_points = 60

    emitter = OutputEmitter()
    handler = SM5EventHandler(game_state=state, emitter=emitter)

    # Own resup cancels active nuke under ID 1
    handler.handle_event(1000, SM5_EVENT_ACTIVATE_NUKE, ['#C1'])
    handler.handle_event(2000, SM5_EVENT_RESUPPLY_AMMO, ['#A1', '#C1'])
    assert (
        f'{DATA_TYPE_IMPORTANT_EVENT}\t2000\t1\t'
        '<font color="#ff0000">Cmd</font>\'s nuke canceled by own resup'
    ) in emitter.emitted_lines

    # Penalty cancels active nuke under ID 2
    handler.handle_event(3000, SM5_EVENT_ACTIVATE_NUKE, ['#C1'])
    handler.handle_event(4000, SM5_EVENT_PENALTY, ['#C1'])
    assert (
        f'{DATA_TYPE_IMPORTANT_EVENT}\t4000\t2\t'
        '<font color="#ff0000">Cmd</font>\'s nuke canceled'
    ) in emitter.emitted_lines

    # Mission end cancels remaining active nuke under ID 3
    handler.handle_event(5000, SM5_EVENT_ACTIVATE_NUKE, ['#C1'])
    handler.cancel_active_nukes_on_mission_end(time_ms=9000)
    assert (
        f'{DATA_TYPE_IMPORTANT_EVENT}\t9000\t3\t'
        '<font color="#ff0000">Cmd</font>\'s nuke activated too late'
    ) in emitter.emitted_lines


def test_fallback_lives_milestones_and_elimination() -> None:
    state = LiveGameState(game_type='SM5')
    state.add_team(team_id=1, name='Fire', color='Red', rgb='#ff0000')
    state.add_team(team_id=2, name='Ice', color='Blue', rgb='#0000ff')
    med = state.add_player(1, '#M1', 'Doc', 1, 'medic')
    med.lives = 6
    att = state.add_player(2, '#A1', 'Hunter', 2, 'scout')
    att.lives = 15

    emitter = OutputEmitter()
    handler = SM5EventHandler(game_state=state, emitter=emitter)

    # Downing medic 6 -> 5 emits Medic milestone
    handler.handle_event(1000, SM5_EVENT_DOWNED_OPPONENT, ['#A1', '#M1'])
    assert med.lives == 5
    assert f'{DATA_TYPE_PLAYER_LIVES}\t1000\t1\t5' in emitter.emitted_lines
    assert (
        f'{DATA_TYPE_IMPORTANT_EVENT}\t1000\t1\t'
        'Medic <font color="#ff0000">Doc</font> has 5 lives left'
    ) in emitter.emitted_lines

    # Dropping medic to 0 emits eliminated & state 4
    med.lives = 1
    handler.handle_event(2000, SM5_EVENT_DOWNED_OPPONENT, ['#A1', '#M1'])
    assert med.lives == 0
    assert med.state == 4
    assert f'{DATA_TYPE_PLAYER_STATE}\t2000\t1\t4\t0' in emitter.emitted_lines
    assert (
        f'{DATA_TYPE_IMPORTANT_EVENT}\t2000\t2\t'
        'Medic <font color="#ff0000">Doc</font> eliminated'
    ) in emitter.emitted_lines


def test_resupply_clears_scout_rapid_fire_and_resumes_sp() -> None:
    state = LiveGameState(game_type='SM5')
    state.add_team(team_id=1, name='Fire', color='Red', rgb='#ff0000')
    state.add_team(team_id=2, name='Ice', color='Blue', rgb='#0000ff')
    scout = state.add_player(1, '#S1', 'Runner', 1, 'scout')
    scout.special_points = 20
    ammo = state.add_player(2, '#A1', 'Loader', 1, 'ammo')
    enemy = state.add_player(3, '#E1', 'Target', 2, 'heavy')

    emitter = OutputEmitter()
    handler = SM5EventHandler(game_state=state, emitter=emitter)

    # Activate rapid fire: -15 SP -> 5 SP
    handler.handle_event(1000, SM5_EVENT_ACTIVATE_RAPID_FIRE, ['#S1'])
    assert scout.rapid_fire is True
    assert scout.special_points == 5

    # Zap while rapid fire is active: no SP gained
    handler.handle_event(2000, SM5_EVENT_DAMAGED_OPPONENT, ['#S1', '#E1'])
    assert scout.special_points == 5

    # Ammo resupply clears rapid_fire and emits 0
    handler.handle_event(3000, SM5_EVENT_RESUPPLY_AMMO, ['#A1', '#S1'])
    assert scout.rapid_fire is False
    assert (
        f'{DATA_TYPE_RAPID_FIRE_STATE}\t3000\t1\t0'
    ) in emitter.emitted_lines
    assert ammo.player_id == 2
    assert enemy.player_id == 3

    # Zap after resupply: SP increments again
    handler.handle_event(4000, SM5_EVENT_DAMAGED_OPPONENT, ['#S1', '#E1'])
    assert scout.special_points == 6
    assert (
        f'{DATA_TYPE_PLAYER_SPECIAL_POINTS}\t4000\t1\t6'
    ) in emitter.emitted_lines


def test_base_awarded_grants_score_and_special_points() -> None:
    state = LiveGameState(game_type='SM5')
    state.add_team(team_id=1, name='Fire', color='Red', rgb='#ff0000')
    state.add_team(team_id=2, name='Ice', color='Blue', rgb='#0000ff')
    cmd = state.add_player(1, '#C1', 'Cmd', 1, 'commander')
    cmd.special_points = 15
    state.add_target(1, '@B1', 'Ice Base', '#0000ff')

    emitter = OutputEmitter()
    handler = SM5EventHandler(game_state=state, emitter=emitter)

    handler.handle_event(5000, SM5_EVENT_BASE_AWARDED, ['#C1', '@B1'])
    assert cmd.score == 1001
    assert cmd.special_points == 20
    assert cmd.shots_fired == 0
    assert (
        f'{DATA_TYPE_PLAYER_SPECIAL_POINTS}\t5000\t1\t20'
    ) in emitter.emitted_lines
    assert (
        f'{DATA_TYPE_IMPORTANT_EVENT}\t5000\t1\t'
        '<font color="#ff0000">Cmd</font> has a nuke'
    ) in emitter.emitted_lines


def test_hitpoints_updates_for_commander_and_heavy_only() -> None:
    state = LiveGameState(game_type='SM5')
    state.add_team(team_id=1, name='Fire', color='Red', rgb='#ff0000')
    state.add_team(team_id=2, name='Ice', color='Blue', rgb='#0000ff')

    cmd = state.add_player(1, '#C1', 'Cmd', 1, 'commander')
    cmd.lives = 10
    cmd.hitpoints = 3

    heavy = state.add_player(2, '#H1', 'Hvy', 1, 'heavy')
    heavy.lives = 10
    heavy.hitpoints = 3

    scout = state.add_player(3, '#S1', 'Sct', 1, 'scout')
    scout.lives = 10
    scout.hitpoints = 1

    enemy_cmd = state.add_player(4, '#E1', 'EnmCmd', 2, 'commander')
    enemy_cmd.lives = 10
    enemy_cmd.hitpoints = 3

    enemy_scout = state.add_player(5, '#E2', 'EnmSct', 2, 'scout')
    enemy_scout.lives = 10
    enemy_scout.hitpoints = 1

    emitter = OutputEmitter()
    handler = SM5EventHandler(game_state=state, emitter=emitter)

    # Scout (shot_strength=1) damages Commander: 3 -> 2 -> 1
    handler.handle_event(1000, SM5_EVENT_DAMAGED_OPPONENT, ['#E2', '#C1'])
    assert cmd.hitpoints == 2
    assert f'{DATA_TYPE_PLAYER_HITPOINTS}\t1000\t1\t2' in emitter.emitted_lines

    handler.handle_event(1500, SM5_EVENT_DAMAGED_OPPONENT, ['#E2', '#C1'])
    assert cmd.hitpoints == 1
    assert f'{DATA_TYPE_PLAYER_HITPOINTS}\t1500\t1\t1' in emitter.emitted_lines

    # Downed by zap: Commander HP -> 0
    handler.handle_event(2000, SM5_EVENT_DOWNED_OPPONENT, ['#E2', '#C1'])
    assert cmd.hitpoints == 0
    assert f'{DATA_TYPE_PLAYER_HITPOINTS}\t2000\t1\t0' in emitter.emitted_lines

    # Commander (shot_strength=2) damages Heavy: 3 -> 1
    handler.handle_event(2500, SM5_EVENT_DAMAGED_OPPONENT, ['#E1', '#H1'])
    assert heavy.hitpoints == 1
    assert f'{DATA_TYPE_PLAYER_HITPOINTS}\t2500\t2\t1' in emitter.emitted_lines

    # Friendly fire by Commander (shot_strength=2) damages Heavy: 3 -> 1
    heavy.hitpoints = 3
    handler.handle_event(2750, SM5_EVENT_DAMAGED_TEAM, ['#C1', '#H1'])
    assert heavy.hitpoints == 1
    assert f'{DATA_TYPE_PLAYER_HITPOINTS}\t2750\t2\t1' in emitter.emitted_lines

    # Missiled: Heavy HP 3 -> 0
    handler.handle_event(3000, SM5_EVENT_MISSILE_DOWN_OPPONENT, ['#E1', '#H1'])
    assert heavy.hitpoints == 0
    assert f'{DATA_TYPE_PLAYER_HITPOINTS}\t3000\t2\t0' in emitter.emitted_lines

    # Nuke detonation: enemy Commander HP 3 -> 0
    cmd.hitpoints = 3
    heavy.hitpoints = 3
    emitter.clear()
    handler.handle_event(4000, SM5_EVENT_DETONATE_NUKE, ['#E1'])
    assert cmd.hitpoints == 0
    assert heavy.hitpoints == 0
    assert f'{DATA_TYPE_PLAYER_HITPOINTS}\t4000\t1\t0' in emitter.emitted_lines
    assert f'{DATA_TYPE_PLAYER_HITPOINTS}\t4000\t2\t0' in emitter.emitted_lines

    # Scout (max_hp == 1) does not emit hitpoint updates
    emitter.clear()
    handler.handle_event(5000, SM5_EVENT_DAMAGED_OPPONENT, ['#E1', '#S1'])
    handler.handle_event(5500, SM5_EVENT_DOWNED_OPPONENT, ['#E1', '#S1'])
    assert not any(
        ev.startswith(f'{DATA_TYPE_PLAYER_HITPOINTS}\t')
        for ev in emitter.emitted_lines
    )


def test_down_by_resupply_tracking_in_sm5_handler() -> None:
    state = LiveGameState(game_type='SM5')
    state.add_team(team_id=1, name='Fire', color='Red', rgb='#ff0000')
    state.add_team(team_id=2, name='Ice', color='Blue', rgb='#0000ff')
    med = state.add_player(1, '#M1', 'Med', 1, 'medic')
    med.lives = 15
    heavy = state.add_player(2, '#H1', 'Hvy', 1, 'heavy')
    heavy.lives = 10
    heavy.hitpoints = 3
    enemy = state.add_player(3, '#E1', 'Enm', 2, 'commander')
    enemy.lives = 15
    enemy.hitpoints = 3

    emitter = OutputEmitter()
    handler = SM5EventHandler(game_state=state, emitter=emitter)

    # Resupply sets down_by_resupply=True and emits updated state if down
    heavy.state = 3
    handler.handle_event(1000, SM5_EVENT_RESUPPLY_LIVES, ['#M1', '#H1'])
    assert heavy.down_by_resupply is True
    assert f'{DATA_TYPE_PLAYER_STATE}\t1000\t2\t3\t1' in emitter.emitted_lines

    # Zap down clears down_by_resupply and emits 0 if down
    emitter.clear()
    handler.handle_event(2000, SM5_EVENT_DOWNED_OPPONENT, ['#E1', '#H1'])
    assert heavy.down_by_resupply is False
    assert f'{DATA_TYPE_PLAYER_STATE}\t2000\t2\t3\t0' in emitter.emitted_lines

    # Resupply again, then missile down clears it
    heavy.down_by_resupply = False
    handler.handle_event(3000, SM5_EVENT_RESUPPLY_AMMO, ['#M1', '#H1'])
    assert heavy.down_by_resupply is True
    handler.handle_event(4000, SM5_EVENT_MISSILE_DOWN_OPPONENT, ['#E1', '#H1'])
    assert heavy.down_by_resupply is False

    # Resupply again, then nuke clears it
    handler.handle_event(5000, SM5_EVENT_RESUPPLY_LIVES, ['#M1', '#H1'])
    assert heavy.down_by_resupply is True
    handler.handle_event(6000, SM5_EVENT_DETONATE_NUKE, ['#E1'])
    assert heavy.down_by_resupply is False


def test_computed_ammo_firing_resupply_and_boost() -> None:
    state = LiveGameState(game_type='SM5')
    state.add_team(team_id=1, name='Fire', color='Red', rgb='#ff0000')
    state.add_team(team_id=2, name='Ice', color='Blue', rgb='#0000ff')
    cmd = state.add_player(1, '#C1', 'Cmd', 1, 'commander')
    cmd.lives = 15
    cmd.shots = 30
    scout = state.add_player(2, '#S1', 'Scout', 1, 'scout')
    scout.lives = 15
    scout.shots = 30
    ammo = state.add_player(3, '#A1', 'Ammo', 1, 'ammo')
    ammo.lives = 10
    ammo.shots = 15
    heavy = state.add_player(4, '#H1', 'Heavy', 1, 'heavy')
    heavy.lives = 10
    heavy.shots = 20
    enemy = state.add_player(5, '#E1', 'Enemy', 2, 'commander')
    enemy.lives = 15
    enemy.shots = 30
    state.add_target(1, '@B1', 'Ice Base', '#0000ff')

    emitter = OutputEmitter()
    handler = SM5EventHandler(game_state=state, emitter=emitter)

    # Firing events decrement shots for non-ammo players
    handler.handle_event(1000, SM5_EVENT_MISS, ['#C1'])
    assert cmd.shots == 29
    assert cmd.shots_fired == 1
    assert f'{DATA_TYPE_PLAYER_SHOTS}\t1000\t1\t29\t1\t0\t0.0%' in (
        emitter.emitted_lines
    )

    handler.handle_event(1100, SM5_EVENT_DAMAGED_OPPONENT, ['#C1', '#E1'])
    assert cmd.shots == 28
    handler.handle_event(1200, SM5_EVENT_HIT_BASE, ['#C1', '@B1'])
    assert cmd.shots == 27
    handler.handle_event(1300, SM5_EVENT_DESTROY_BASE, ['#C1', '@B1'])
    assert cmd.shots == 26
    handler.handle_event(1400, SM5_EVENT_CLAIM_BEACON, ['#C1'])
    assert cmd.shots == 23

    # Shot empty and warbot zap do not decrement shots
    handler.handle_event(1500, SM5_EVENT_SHOT_EMPTY, ['#C1'])
    assert cmd.shots == 23
    handler.handle_event(1600, SM5_EVENT_WARBOT_ZAP, ['#C1', '#E1'])
    assert cmd.shots == 23

    # Ammo role never decrements shots
    handler.handle_event(1700, SM5_EVENT_MISS, ['#A1'])
    assert ammo.shots == 15
    assert ammo.shots_fired == 1

    # Shots clamp at 0
    scout.shots = 1
    handler.handle_event(1800, SM5_EVENT_CLAIM_BEACON, ['#S1'])
    assert scout.shots == 0

    # Individual resupply ammo adds ammo_shots_gain capped at max_shots
    handler.handle_event(2000, SM5_EVENT_RESUPPLY_AMMO, ['#A1', '#S1'])
    assert scout.shots == 10
    cmd.shots = 58
    handler.handle_event(2100, SM5_EVENT_RESUPPLY_AMMO, ['#A1', '#C1'])
    assert cmd.shots == 60
    # Ammo role does not change on resupply
    handler.handle_event(2200, SM5_EVENT_RESUPPLY_AMMO, ['#A1', '#A1'])
    assert ammo.shots == 15

    # Ammo boost updates eligible teammates (not actor, not down past grace)
    scout.shots = 20
    heavy.shots = 10
    heavy.state = 3
    heavy.down_start_time_ms = 2500
    # At 3000ms, heavy is within 700ms grace period -> eligible
    handler.handle_event(3000, SM5_EVENT_AMMO_BOOST, ['#C1'])
    assert scout.shots == 30
    assert heavy.shots == 15
    assert cmd.shots == 60

    # Heavy down past grace period (2500 + 800 > 700) -> not boosted
    heavy.shots = 10
    handler.handle_event(3300, SM5_EVENT_AMMO_BOOST, ['#C1'])
    assert heavy.shots == 10
    assert scout.shots == 40


def test_authoritative_ammo_stops_computed_ammo() -> None:
    state = LiveGameState(game_type='SM5')
    state.has_authoritative_ammo = True
    state.add_team(team_id=1, name='Fire', color='Red', rgb='#ff0000')
    state.add_team(team_id=2, name='Ice', color='Blue', rgb='#0000ff')
    cmd = state.add_player(1, '#C1', 'Cmd', 1, 'commander')
    cmd.lives = 15
    cmd.shots = 30
    scout = state.add_player(2, '#S1', 'Scout', 1, 'scout')
    scout.lives = 15
    scout.shots = 20
    ammo = state.add_player(3, '#A1', 'Ammo', 1, 'ammo')
    ammo.lives = 10
    ammo.shots = 15
    enemy = state.add_player(4, '#E1', 'Enemy', 2, 'commander')
    enemy.lives = 15

    emitter = OutputEmitter()
    handler = SM5EventHandler(game_state=state, emitter=emitter)

    handler.handle_event(1000, SM5_EVENT_DAMAGED_OPPONENT, ['#C1', '#E1'])
    assert cmd.shots == 30
    assert cmd.shots_fired == 1
    assert cmd.shots_hit == 1

    handler.handle_event(2000, SM5_EVENT_RESUPPLY_AMMO, ['#A1', '#S1'])
    assert scout.shots == 20

    handler.handle_event(3000, SM5_EVENT_AMMO_BOOST, ['#C1'])
    assert scout.shots == 20


def test_hitpoints_damaged_while_resettable() -> None:
    state = LiveGameState(game_type='SM5')
    state.add_team(team_id=1, name='Fire', color='Red', rgb='#ff0000')
    state.add_team(team_id=2, name='Ice', color='Blue', rgb='#0000ff')

    heavy = state.add_player(1, '#H1', 'Hvy', 1, 'heavy')
    heavy.lives = 10
    heavy.state = 2  # Resettable
    heavy.hitpoints = 3

    enemy_cmd = state.add_player(2, '#E1', 'EnmCmd', 2, 'commander')
    enemy_cmd.lives = 10

    emitter = OutputEmitter()
    handler = SM5EventHandler(game_state=state, emitter=emitter)

    handler.handle_event(5000, SM5_EVENT_DAMAGED_OPPONENT, ['#E1', '#H1'])
    assert heavy.hitpoints == 1
    assert f'{DATA_TYPE_PLAYER_HITPOINTS}\t5000\t1\t1' in emitter.emitted_lines


def test_nuke_defense_and_prevention_important_events() -> None:
    state = LiveGameState(game_type='SM5')
    state.add_team(team_id=1, name='Fire', color='Red', rgb='#ff0000')
    state.add_team(team_id=2, name='Ice', color='Blue', rgb='#0000ff')

    cmd = state.add_player(1, '#C1', 'Alpha', 1, 'commander')
    cmd.special_points = 60
    mate = state.add_player(2, '#T1', 'FireScout', 1, 'scout')
    mate.lives = 15
    e_scout = state.add_player(3, '#E1', 'IceScout', 2, 'scout')
    e_scout.lives = 15
    e_cmd = state.add_player(4, '#E2', 'IceCmd', 2, 'commander')
    e_cmd.lives = 15
    e_heavy = state.add_player(5, '#E3', 'IceHeavy', 2, 'heavy')
    e_heavy.lives = 10

    emitter = OutputEmitter()
    handler = SM5EventHandler(game_state=state, emitter=emitter)

    # Canceled nuke should not emit defense messages
    handler.handle_event(1000, SM5_EVENT_ACTIVATE_NUKE, ['#C1'])
    handler.handle_event(2000, SM5_EVENT_DAMAGED_OPPONENT, ['#E1', '#C1'])
    handler.handle_event(3000, SM5_EVENT_DOWNED_OPPONENT, ['#C1', '#E1'])
    handler.handle_event(4000, SM5_EVENT_DOWNED_OPPONENT, ['#E2', '#C1'])

    important_prefix = f'{DATA_TYPE_IMPORTANT_EVENT}\t'
    assert not any('defends' in line for line in emitter.emitted_lines)

    # Reset and run active nuke with all 3 defense/prevention scenarios
    emitter.emitted_lines.clear()
    cmd.hitpoints = 3
    cmd.state = 0
    handler.handle_event(10000, SM5_EVENT_ACTIVATE_NUKE, ['#C1'])

    # Rule 1: Alpha zapped by IceScout, Alpha downs IceScout
    handler.handle_event(11000, SM5_EVENT_DAMAGED_OPPONENT, ['#E1', '#C1'])
    handler.handle_event(12000, SM5_EVENT_DOWNED_OPPONENT, ['#C1', '#E1'])

    # Rule 2: Alpha zapped by IceCmd, FireScout downs IceCmd (missile)
    handler.handle_event(13000, SM5_EVENT_DAMAGED_OPPONENT, ['#E2', '#C1'])
    handler.handle_event(14000, SM5_EVENT_MISSILE_DOWN_OPPONENT, ['#T1', '#E2'])

    # Rule 3: Alpha zapped by IceHeavy, IceCmd downs IceHeavy (friendly fire)
    handler.handle_event(15000, SM5_EVENT_DAMAGED_OPPONENT, ['#E3', '#C1'])
    handler.handle_event(16000, SM5_EVENT_DOWNED_TEAM, ['#E2', '#E3'])

    handler.handle_event(20000, SM5_EVENT_DETONATE_NUKE, ['#C1'])

    imp_20k = [
        line
        for line in emitter.emitted_lines
        if line.startswith(f'{important_prefix}20000\t')
    ]
    assert len(imp_20k) == 4
    assert '<font color="#ff0000">Alpha</font> detonates nuke' in imp_20k[0]
    assert imp_20k[1].endswith(
        'Commander <font color="#ff0000">Alpha</font> '
        'defends nuke against <font color="#0000ff">IceScout</font>'
    )
    assert imp_20k[2].endswith(
        '<font color="#ff0000">FireScout</font> defends '
        '<font color="#ff0000">Alpha</font>\'s nuke against '
        '<font color="#0000ff">IceCmd</font>'
    )
    assert imp_20k[3].endswith(
        '<font color="#0000ff">IceCmd</font> prevents '
        '<font color="#0000ff">IceHeavy</font> from stopping '
        '<font color="#ff0000">Alpha</font>\'s nuke'
    )

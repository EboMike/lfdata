from lfdata.model.gametypes.sm5_nuke_defense import (
    NukeDefenseEvent,
    NukeDefenseKind,
    NukeDefenseTracker,
    format_nuke_defense_segments,
    format_nuke_defense_text,
)


def test_self_defend_and_formatting() -> None:
    tracker = NukeDefenseTracker()
    tracker.on_nuke_activated(commander_id='P1', commander_team=0)
    tracker.on_player_zapped(
        attacker_id='P2',
        attacker_team=1,
        target_id='P1',
        target_team=0,
    )
    tracker.on_player_downed(
        downer_id='P1',
        downer_team=0,
        victim_id='P2',
        victim_team=1,
    )

    events = tracker.on_nuke_detonated(commander_id='P1')
    assert events == [
        NukeDefenseEvent(
            kind=NukeDefenseKind.SELF_DEFEND,
            commander_id='P1',
            attacker_id='P2',
            downer_id='P1',
        )
    ]
    assert (
        format_nuke_defense_text(
            event=events[0],
            commander_name='Alpha',
            attacker_name='Bravo',
            downer_name='Alpha',
        )
        == 'Commander Alpha defends nuke against Bravo'
    )
    assert format_nuke_defense_segments(
        event=events[0],
        commander_name='Alpha',
        attacker_name='Bravo',
        downer_name='Alpha',
    ) == [
        ('Commander ', None),
        ('Alpha', 'Alpha'),
        (' defends nuke against ', None),
        ('Bravo', 'Bravo'),
    ]


def test_teammate_defend_and_friendly_fire_prevent_formatting() -> None:
    tracker = NukeDefenseTracker()
    tracker.on_nuke_activated(commander_id=10, commander_team=1)

    # Attacker 1 gets downed by nuker's teammate
    tracker.on_player_zapped(
        attacker_id=20,
        attacker_team=2,
        target_id=10,
        target_team=1,
    )
    tracker.on_player_downed(
        downer_id=11,
        downer_team=1,
        victim_id=20,
        victim_team=2,
    )

    # Attacker 2 gets downed by own teammate through friendly fire
    tracker.on_player_zapped(
        attacker_id=21,
        attacker_team=2,
        target_id=10,
        target_team=1,
    )
    tracker.on_player_downed(
        downer_id=22,
        downer_team=2,
        victim_id=21,
        victim_team=2,
    )

    events = tracker.on_nuke_detonated(commander_id=10)
    assert events == [
        NukeDefenseEvent(
            kind=NukeDefenseKind.TEAMMATE_DEFEND,
            commander_id=10,
            attacker_id=20,
            downer_id=11,
        ),
        NukeDefenseEvent(
            kind=NukeDefenseKind.FRIENDLY_FIRE_PREVENT,
            commander_id=10,
            attacker_id=21,
            downer_id=22,
        ),
    ]
    assert (
        format_nuke_defense_text(
            event=events[0],
            commander_name='Alpha',
            attacker_name='Bravo',
            downer_name='Teammate',
        )
        == "Teammate defends Alpha's nuke against Bravo"
    )
    assert (
        format_nuke_defense_text(
            event=events[1],
            commander_name='Alpha',
            attacker_name='Charlie',
            downer_name='BlueBuddy',
        )
        == "BlueBuddy prevents Charlie from stopping Alpha's nuke"
    )


def test_cancel_reset_and_edge_cases() -> None:
    tracker = NukeDefenseTracker()

    # Zap before nuke activation must not count
    tracker.on_player_zapped(
        attacker_id='P2',
        attacker_team=1,
        target_id='P1',
        target_team=0,
    )
    tracker.on_nuke_activated(commander_id='P1', commander_team=0)
    tracker.on_player_downed(
        downer_id='P1',
        downer_team=0,
        victim_id='P2',
        victim_team=1,
    )
    assert tracker.on_nuke_detonated(commander_id='P1') == []

    # Canceled nuke discards state so next nuke does not inherit attackers
    tracker.on_nuke_activated(commander_id='P1', commander_team=0)
    tracker.on_player_zapped(
        attacker_id='P2',
        attacker_team=1,
        target_id='P1',
        target_team=0,
    )
    tracker.on_player_downed(
        downer_id='P3',
        downer_team=0,
        victim_id='P2',
        victim_team=1,
    )
    tracker.on_nuke_canceled(commander_id='P1')
    tracker.on_nuke_activated(commander_id='P1', commander_team=0)
    assert tracker.on_nuke_detonated(commander_id='P1') == []

    # Friendly zap on commander, self-down on attacker, and 3rd team downer
    tracker.on_nuke_activated(commander_id='P1', commander_team=0)
    tracker.on_player_zapped(
        attacker_id='P3',
        attacker_team=0,
        target_id='P1',
        target_team=0,
    )
    tracker.on_player_zapped(
        attacker_id='P2',
        attacker_team=1,
        target_id='P1',
        target_team=0,
    )
    tracker.on_player_downed(
        downer_id='P2',
        downer_team=1,
        victim_id='P2',
        victim_team=1,
    )
    tracker.on_player_downed(
        downer_id='P9',
        downer_team=2,
        victim_id='P2',
        victim_team=1,
    )
    assert tracker.on_nuke_detonated(commander_id='P1') == []

    # Double-tap down does not overwrite original downer
    tracker.on_nuke_activated(commander_id='P1', commander_team=0)
    tracker.on_player_zapped(
        attacker_id='P2',
        attacker_team=1,
        target_id='P1',
        target_team=0,
    )
    tracker.on_player_downed(
        downer_id='P3',
        downer_team=0,
        victim_id='P2',
        victim_team=1,
    )
    tracker.on_player_downed(
        downer_id='P1',
        downer_team=0,
        victim_id='P2',
        victim_team=1,
    )
    res = tracker.on_nuke_detonated(commander_id='P1')
    assert len(res) == 1
    assert res[0].kind == NukeDefenseKind.TEAMMATE_DEFEND
    assert res[0].downer_id == 'P3'

    tracker.on_nuke_activated(commander_id='P1', commander_team=0)
    tracker.reset()
    assert tracker.on_nuke_detonated(commander_id='P1') == []

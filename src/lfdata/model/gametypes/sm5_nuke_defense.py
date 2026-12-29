"""Tracking and formatting for Space Marines 5 (SM5) nuke defense events.

This module tracks active SM5 nukes from activation through detonation or
cancellation to detect when an attacking opponent who zaps the nuking
commander is downed before the nuke detonates, and formats the corresponding
important game messages.

Usage example:
    from lfdata.model.gametypes.sm5_nuke_defense import (
        NukeDefenseTracker,
        format_nuke_defense_text,
    )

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
"""

import dataclasses
import enum

PlayerKey = int | str
TeamKey = int | str


class NukeDefenseKind(enum.Enum):
    """Classification of how an active nuke was defended before detonation.

    Attributes:
        SELF_DEFEND: The nuking commander downed the attacker.
        TEAMMATE_DEFEND: A teammate of the nuking commander downed the
            attacker.
        FRIENDLY_FIRE_PREVENT: A teammate of the attacker downed the attacker
            via friendly fire.
    """

    SELF_DEFEND = 'self_defend'
    TEAMMATE_DEFEND = 'teammate_defend'
    FRIENDLY_FIRE_PREVENT = 'friendly_fire_prevent'


@dataclasses.dataclass(frozen=True)
class NukeDefenseEvent:
    """Resolved nuke defense or prevention event emitted at detonation.

    Attributes:
        kind: Classification of the defense or prevention.
        commander_id: Identifier of the commander who activated the nuke.
        attacker_id: Identifier of the opponent who zapped the commander.
        downer_id: Identifier of the player who downed the attacker.
    """

    kind: NukeDefenseKind
    commander_id: PlayerKey
    attacker_id: PlayerKey
    downer_id: PlayerKey


@dataclasses.dataclass
class _ActiveNukeState:
    """Internal per-nuke tracking state for attackers and defenders.

    Attributes:
        commander_id: Identifier of the nuking commander.
        commander_team: Team identifier of the nuking commander.
        attackers: Opponents who zapped the commander while not yet downed.
        defended_by: Ordered mapping from downed attacker ID to
            `(downer_id, NukeDefenseKind)`.
    """

    commander_id: PlayerKey
    commander_team: TeamKey
    attackers: set[PlayerKey] = dataclasses.field(default_factory=set)
    defended_by: dict[PlayerKey, tuple[PlayerKey, NukeDefenseKind]] = (
        dataclasses.field(default_factory=dict)
    )


def _classify_defense(
    commander_id: PlayerKey,
    commander_team: TeamKey,
    downer_id: PlayerKey,
    downer_team: TeamKey,
    victim_team: TeamKey,
) -> NukeDefenseKind | None:
    """Determines the defense kind from team and player relationships.

    Args:
        commander_id: Nuking commander identifier.
        commander_team: Nuking commander team identifier.
        downer_id: Player identifier who downed the attacker.
        downer_team: Team identifier of the downer.
        victim_team: Team identifier of the downed attacker.

    Returns:
        NukeDefenseKind | None: Matching classification, or None if unrelated.
    """
    if downer_id == commander_id:
        return NukeDefenseKind.SELF_DEFEND
    if downer_team == commander_team:
        return NukeDefenseKind.TEAMMATE_DEFEND
    if downer_team == victim_team:
        return NukeDefenseKind.FRIENDLY_FIRE_PREVENT
    return None


class NukeDefenseTracker:
    """Tracks active nukes to detect defenses and preventions on detonation.

    Maintains per-commander active nuke state across activation, enemy zaps,
    attacker downs, cancellation, and detonation.
    """

    def __init__(self) -> None:
        """Initializes an empty active-nuke tracker."""
        self._active_nukes: dict[PlayerKey, _ActiveNukeState] = {}

    def reset(self) -> None:
        """Clears all tracked active nukes."""
        self._active_nukes.clear()

    def on_nuke_activated(
        self,
        commander_id: PlayerKey,
        commander_team: TeamKey,
    ) -> None:
        """Starts tracking an active nuke for a commander.

        Args:
            commander_id: Identifier of the commander activating the nuke.
            commander_team: Team identifier of the commander.
        """
        self._active_nukes[commander_id] = _ActiveNukeState(
            commander_id=commander_id,
            commander_team=commander_team,
        )

    def on_nuke_canceled(self, commander_id: PlayerKey) -> None:
        """Discards tracked state when an active nuke is canceled.

        Args:
            commander_id: Identifier of the commander whose nuke was canceled.
        """
        self._active_nukes.pop(commander_id, None)

    def on_player_zapped(
        self,
        attacker_id: PlayerKey,
        attacker_team: TeamKey,
        target_id: PlayerKey,
        target_team: TeamKey,
    ) -> None:
        """Records an enemy zap against a commander with an active nuke.

        Args:
            attacker_id: Identifier of the attacking player.
            attacker_team: Team identifier of the attacking player.
            target_id: Identifier of the zapped player.
            target_team: Team identifier of the zapped player.
        """
        active = self._active_nukes.get(target_id)
        if active is None:
            return
        if attacker_id == target_id or attacker_team == target_team:
            return
        if attacker_team == active.commander_team:
            return
        active.attackers.add(attacker_id)

    def on_player_downed(
        self,
        downer_id: PlayerKey,
        downer_team: TeamKey,
        victim_id: PlayerKey,
        victim_team: TeamKey,
    ) -> None:
        """Records a qualifying down of an active nuke attacker.

        Args:
            downer_id: Identifier of the player who downed the attacker.
            downer_team: Team identifier of the downer.
            victim_id: Identifier of the downed player.
            victim_team: Team identifier of the downed player.
        """
        if downer_id == victim_id or not self._active_nukes:
            return
        for active in self._active_nukes.values():
            if victim_id not in active.attackers:
                continue
            kind = _classify_defense(
                commander_id=active.commander_id,
                commander_team=active.commander_team,
                downer_id=downer_id,
                downer_team=downer_team,
                victim_team=victim_team,
            )
            if kind is None:
                continue
            active.attackers.discard(victim_id)
            active.defended_by[victim_id] = (downer_id, kind)

    def on_nuke_detonated(
        self, commander_id: PlayerKey
    ) -> list[NukeDefenseEvent]:
        """Finalizes an active nuke at detonation and returns defense events.

        Args:
            commander_id: Identifier of the commander detonating the nuke.

        Returns:
            list[NukeDefenseEvent]: Ordered list of defense and prevention
                events recorded while the nuke was active.
        """
        active = self._active_nukes.pop(commander_id, None)
        if active is None:
            return []
        return [
            NukeDefenseEvent(
                kind=kind,
                commander_id=commander_id,
                attacker_id=attacker_id,
                downer_id=downer_id,
            )
            for attacker_id, (downer_id, kind) in active.defended_by.items()
        ]


def format_nuke_defense_segments(
    event: NukeDefenseEvent,
    commander_name: str,
    attacker_name: str,
    downer_name: str,
) -> list[tuple[str, str | None]]:
    """Formats a nuke defense event as color-tagged text segments.

    Args:
        event: The resolved nuke defense event.
        commander_name: Display name (or preformatted string) of commander.
        attacker_name: Display name (or preformatted string) of attacker.
        downer_name: Display name (or preformatted string) of downer.

    Returns:
        list[tuple[str, str | None]]: Pairs of `(text, color_lookup_name)`.
    """
    if event.kind == NukeDefenseKind.SELF_DEFEND:
        return [
            ('Commander ', None),
            (commander_name, commander_name),
            (' defends nuke against ', None),
            (attacker_name, attacker_name),
        ]
    if event.kind == NukeDefenseKind.TEAMMATE_DEFEND:
        return [
            (downer_name, downer_name),
            (' defends ', None),
            (commander_name, commander_name),
            ("'s nuke against ", None),
            (attacker_name, attacker_name),
        ]
    return [
        (downer_name, downer_name),
        (' prevents ', None),
        (attacker_name, attacker_name),
        (' from stopping ', None),
        (commander_name, commander_name),
        ("'s nuke", None),
    ]


def format_nuke_defense_text(
    event: NukeDefenseEvent,
    commander_name: str,
    attacker_name: str,
    downer_name: str,
) -> str:
    """Formats a nuke defense event as a single message string.

    Args:
        event: The resolved nuke defense event.
        commander_name: Display or HTML-formatted name of the commander.
        attacker_name: Display or HTML-formatted name of the attacker.
        downer_name: Display or HTML-formatted name of the downer.

    Returns:
        str: Formatted important game event message.
    """
    segments = format_nuke_defense_segments(
        event=event,
        commander_name=commander_name,
        attacker_name=attacker_name,
        downer_name=downer_name,
    )
    return ''.join(text for text, _ in segments)

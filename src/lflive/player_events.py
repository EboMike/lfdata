"""Per-player HUD event tracking and protocol emission for lflive.

This module implements `PlayerEventTracker`, which formats and emits protocol
type 32 (`DATA_TYPE_PLAYER_EVENT`) messages for every player involved in SM5
and Laserball game events, matching the offline video overlay logic (zap
bundling, double-down detection, missile lock follow-ups, base-zap bundling,
and resupply/double-resupply updates).

Usage example:
    from lflive.emitter import OutputEmitter
    from lflive.player_events import PlayerEventTracker
    from lflive.state.game_state import LiveGameState

    state = LiveGameState()
    emitter = OutputEmitter()
    tracker = PlayerEventTracker(game_state=state, emitter=emitter)
"""

from __future__ import annotations

import dataclasses
import re

from lfdata.model.gametypes.laserball_events import (
    LASERBALL_EVENT_BLOCK,
    LASERBALL_EVENT_CLEAR,
    LASERBALL_EVENT_GOAL,
    LASERBALL_EVENT_PASS,
    LASERBALL_EVENT_STEAL,
)
from lfdata.model.gametypes.sm5_events import (
    SM5_EVENT_ACTIVATE_RAPID_FIRE,
    SM5_EVENT_AMMO_BOOST,
    SM5_EVENT_DAMAGED_OPPONENT,
    SM5_EVENT_DAMAGED_TEAM,
    SM5_EVENT_DESTROY_BASE,
    SM5_EVENT_DOWNED_OPPONENT,
    SM5_EVENT_DOWNED_TEAM,
    SM5_EVENT_HIT_BASE,
    SM5_EVENT_LIFE_BOOST,
    SM5_EVENT_LOCKING,
    SM5_EVENT_MISSILE_BASE_DAMAGE,
    SM5_EVENT_MISSILE_BASE_DESTROY,
    SM5_EVENT_MISSILE_BASE_MISS,
    SM5_EVENT_MISSILE_DAMAGE_OPPONENT,
    SM5_EVENT_MISSILE_DAMAGE_TEAM,
    SM5_EVENT_MISSILE_DOWN_OPPONENT,
    SM5_EVENT_MISSILE_DOWN_TEAM,
    SM5_EVENT_MISSILE_MISS,
    SM5_EVENT_PENALTY,
    SM5_EVENT_RESUPPLY_AMMO,
    SM5_EVENT_RESUPPLY_LIVES,
)
from lflive.emitter import OutputEmitter, format_colored_name
from lflive.important_events import lookup_role_stats
from lflive.state.game_state import LiveGameState
from lflive.state.player_state import LivePlayerState
from lflive.state.target_state import LiveTargetState

BASE_ZAP_BUNDLE_WINDOW_MS: int = 8000
DOUBLE_DOWN_WINDOW_MS: int = 1000
DOUBLE_RESUPPLY_WINDOW_MS: int = 1000

_ZAP_EVENT_TYPES: tuple[str, ...] = (
    SM5_EVENT_DAMAGED_OPPONENT,
    SM5_EVENT_DOWNED_OPPONENT,
    SM5_EVENT_DAMAGED_TEAM,
    SM5_EVENT_DOWNED_TEAM,
)

_MISSILE_OUTCOME_TYPES: tuple[str, ...] = (
    SM5_EVENT_MISSILE_DOWN_OPPONENT,
    SM5_EVENT_MISSILE_DOWN_TEAM,
    SM5_EVENT_MISSILE_DAMAGE_OPPONENT,
    SM5_EVENT_MISSILE_DAMAGE_TEAM,
    SM5_EVENT_MISSILE_MISS,
    SM5_EVENT_MISSILE_BASE_MISS,
    SM5_EVENT_MISSILE_BASE_DAMAGE,
    SM5_EVENT_MISSILE_BASE_DESTROY,
)

_MISSILE_PLAYER_HIT_TYPES: tuple[str, ...] = (
    SM5_EVENT_MISSILE_DOWN_OPPONENT,
    SM5_EVENT_MISSILE_DOWN_TEAM,
    SM5_EVENT_MISSILE_DAMAGE_OPPONENT,
    SM5_EVENT_MISSILE_DAMAGE_TEAM,
)


@dataclasses.dataclass
class _ZapBundleEntry:
    """Tracks the most recent zap event for bundling consecutive hits."""

    event_id: int
    event_type: str
    actor_id: str
    target_id: str
    base_desc: str
    zap_count: int = 1


@dataclasses.dataclass
class _BaseZapEntry:
    """Tracks a recent base zap event for bundling within 8 seconds."""

    event_id: int
    target_id: str | None
    last_time_ms: int
    zap_count: int = 1
    destroyed: bool = False


@dataclasses.dataclass
class _LockEntry:
    """Tracks an active missile lock event awaiting outcome follow-up."""

    event_id: int
    actor_id: str
    target_id: str | None


@dataclasses.dataclass
class _ReceivedResupplyEntry:
    """Tracks the most recent ammo or life resupply received by a player."""

    time_ms: int
    actor_name: str
    event_id: int | None = None


@dataclasses.dataclass
class _GivenResupplyEntry:
    """Tracks a resupply given by a player to a specific target."""

    time_ms: int
    event_id: int
    resupply_type: str
    target_name: str


@dataclasses.dataclass
class _DownZapInfo:
    """Tracks consecutive downing zaps on a target for Double detection."""

    time_ms: int
    count: int


def insert_zap_multiplier(text: str, count: int) -> str:
    """Inserts a zap multiplier (e.g. ``x2``, ``x3``) after zap/Zapped.

    Args:
        text: Base zap description string.
        count: Total consecutive zap count.

    Returns:
        str: Description string with multiplier inserted.

    Usage example:
        desc = insert_zap_multiplier(text='Zapped Ace', count=2)
    """
    multiplier = f' x{count}'
    if re.search(r'(?i)zapped', text):
        return re.sub(
            r'(?i)zapped',
            lambda m: f'{m.group(0)}{multiplier}',
            text,
            count=1,
        )
    if re.search(r'(?i)zap', text):
        return re.sub(
            r'(?i)zap',
            lambda m: f'{m.group(0)}{multiplier}',
            text,
            count=1,
        )
    return text


def format_hp_boxes(hp: int, max_hp: int, rgb: str | None) -> str:
    """Formats hitpoint status boxes with optional team color font tag.

    Args:
        hp: Current remaining hitpoints.
        max_hp: Maximum hitpoints for the role.
        rgb: Optional hex team color string.

    Returns:
        str: Formatted hitpoint boxes string.

    Usage example:
        boxes = format_hp_boxes(hp=1, max_hp=3, rgb='#FF0000')
    """
    clamped = max(0, min(max_hp, hp))
    boxes = '■' * clamped + '□' * (max_hp - clamped)
    if rgb:
        return f'<font color="{rgb}">{boxes}</font>'
    return boxes


class PlayerEventTracker:
    """Tracks per-player HUD event state and emits type 32 messages.

    Attributes:
        game_state: Active LiveGameState container.
        emitter: Optional OutputEmitter for broadcasting type 32 events.
    """

    def __init__(
        self,
        game_state: LiveGameState,
        emitter: OutputEmitter | None = None,
    ) -> None:
        """Initializes the player event tracker.

        Args:
            game_state: Active LiveGameState instance.
            emitter: Optional OutputEmitter instance.
        """
        self.game_state = game_state
        self.emitter = emitter
        self._last_zap_by_viewer: dict[int, _ZapBundleEntry] = {}
        self._base_zaps_by_actor: dict[int, list[_BaseZapEntry]] = {}
        self._locks_by_viewer: dict[int, list[_LockEntry]] = {}
        self._down_zap_info: dict[str, _DownZapInfo] = {}
        self._last_ammo_resup_rx: dict[int, _ReceivedResupplyEntry] = {}
        self._last_medic_resup_rx: dict[int, _ReceivedResupplyEntry] = {}
        self._last_ammo_resup_tx: dict[
            tuple[int, int], _GivenResupplyEntry
        ] = {}
        self._last_medic_resup_tx: dict[
            tuple[int, int], _GivenResupplyEntry
        ] = {}

    def reset(self) -> None:
        """Clears all per-player event tracking state.

        Usage example:
            tracker.reset()
        """
        self._last_zap_by_viewer.clear()
        self._base_zaps_by_actor.clear()
        self._locks_by_viewer.clear()
        self._down_zap_info.clear()
        self._last_ammo_resup_rx.clear()
        self._last_medic_resup_rx.clear()
        self._last_ammo_resup_tx.clear()
        self._last_medic_resup_tx.clear()

    def _colored_player(self, player: LivePlayerState | None) -> str:
        """Returns player name wrapped in HTML team color font tag."""
        if not player:
            return 'Unknown'
        team = self.game_state.teams.get(player.team_id)
        rgb = team.rgb if team else None
        return format_colored_name(name=player.name, rgb=rgb)

    def _colored_target(self, target: LiveTargetState | None) -> str:
        """Returns target name wrapped in HTML target color font tag."""
        if not target:
            return 'base'
        return format_colored_name(name=target.name, rgb=target.rgb)

    def _emit_new(
        self,
        time_ms: int,
        player_id: int,
        message: str,
        clear_zap_bundle: bool = True,
    ) -> int | None:
        """Emits a new player event and returns its allocated event ID."""
        if clear_zap_bundle:
            self._last_zap_by_viewer.pop(player_id, None)
        if not self.emitter:
            return None
        eid, _ = self.emitter.emit_player_event(
            time_ms=time_ms,
            player_id=player_id,
            message=message,
        )
        return eid

    def _emit_update(
        self,
        time_ms: int,
        player_id: int,
        event_id: int,
        message: str,
    ) -> None:
        """Re-emits an existing player event ID with updated text."""
        if not self.emitter:
            return
        self.emitter.emit_player_event(
            time_ms=time_ms,
            player_id=player_id,
            message=message,
            event_id=event_id,
        )

    def handle_sm5_event(
        self,
        time_ms: int,
        code: str,
        actor: LivePlayerState,
        target_player: LivePlayerState | None,
        target_obj: LiveTargetState | None,
        prev_target_hp: int,
        prev_target_state: int,
    ) -> None:
        """Processes an SM5 event and emits per-player HUD events.

        Args:
            time_ms: Elapsed game time in milliseconds.
            code: 4-character SM5 event code.
            actor: Player who initiated the event.
            target_player: Target player, if any.
            target_obj: Target base/object, if any.
            prev_target_hp: Target player hitpoints prior to event handling.
            prev_target_state: Target player state prior to event handling.

        Usage example:
            tracker.handle_sm5_event(
                time_ms=5000,
                code='0206',
                actor=actor,
                target_player=target,
                target_obj=None,
                prev_target_hp=1,
                prev_target_state=0,
            )
        """
        if not self.emitter:
            return

        if code in (SM5_EVENT_HIT_BASE, SM5_EVENT_DESTROY_BASE):
            self._handle_base_zap(
                time_ms=time_ms,
                code=code,
                actor=actor,
                target_obj=target_obj,
            )
        elif code in _ZAP_EVENT_TYPES:
            self._handle_player_zap(
                time_ms=time_ms,
                code=code,
                actor=actor,
                target=target_player,
                prev_target_hp=prev_target_hp,
                prev_target_state=prev_target_state,
            )
        elif code == SM5_EVENT_LOCKING:
            self._handle_locking(
                time_ms=time_ms,
                actor=actor,
                target=target_player,
            )
        elif code in _MISSILE_OUTCOME_TYPES:
            self._handle_missile_outcome(
                time_ms=time_ms,
                code=code,
                actor=actor,
                target_player=target_player,
                target_obj=target_obj,
                prev_target_state=prev_target_state,
            )
        elif code in (SM5_EVENT_RESUPPLY_AMMO, SM5_EVENT_RESUPPLY_LIVES):
            self._handle_resupply(
                time_ms=time_ms,
                code=code,
                actor=actor,
                target=target_player,
            )
        elif code in (SM5_EVENT_AMMO_BOOST, SM5_EVENT_LIFE_BOOST):
            self._handle_boost(
                time_ms=time_ms,
                code=code,
                actor=actor,
            )
        elif code == SM5_EVENT_PENALTY:
            self._emit_new(
                time_ms=time_ms,
                player_id=actor.player_id,
                message='Received a penalty',
            )
        elif code == SM5_EVENT_ACTIVATE_RAPID_FIRE:
            self._emit_new(
                time_ms=time_ms,
                player_id=actor.player_id,
                message='Activated rapid fire',
            )

    def handle_laserball_event(
        self,
        time_ms: int,
        code: str,
        actor: LivePlayerState,
        target: LivePlayerState | None,
    ) -> None:
        """Processes a Laserball event and emits per-player HUD events.

        Args:
            time_ms: Elapsed game time in milliseconds.
            code: 4-character Laserball event code.
            actor: Player who initiated the event.
            target: Target player, if any.

        Usage example:
            tracker.handle_laserball_event(
                time_ms=8000,
                code='1104',
                actor=scorer,
                target=None,
            )
        """
        if not self.emitter:
            return

        actor_name = self._colored_player(actor)
        target_name = self._colored_player(target) if target else ''

        if code == LASERBALL_EVENT_BLOCK:
            self._emit_new(
                time_ms=time_ms,
                player_id=actor.player_id,
                message=f'Blocked {target_name}',
            )
            if target:
                self._emit_new(
                    time_ms=time_ms,
                    player_id=target.player_id,
                    message=f'Blocked by {actor_name}',
                )
        elif code == LASERBALL_EVENT_STEAL:
            self._emit_new(
                time_ms=time_ms,
                player_id=actor.player_id,
                message=f'Stole ball from {target_name}',
            )
            if target:
                self._emit_new(
                    time_ms=time_ms,
                    player_id=target.player_id,
                    message=f'Ball stolen by {actor_name}',
                )
        elif code == LASERBALL_EVENT_PASS:
            if target:
                self._emit_new(
                    time_ms=time_ms,
                    player_id=actor.player_id,
                    message=f'Passed ball to {target_name}',
                )
                self._emit_new(
                    time_ms=time_ms,
                    player_id=target.player_id,
                    message=f'Ball passed by {actor_name}',
                )
        elif code == LASERBALL_EVENT_GOAL:
            self._emit_new(
                time_ms=time_ms,
                player_id=actor.player_id,
                message='SCORED A GOAL',
            )
        elif code == LASERBALL_EVENT_CLEAR:
            if target:
                self._emit_new(
                    time_ms=time_ms,
                    player_id=actor.player_id,
                    message=f'Cleared ball to {target_name}',
                )
                self._emit_new(
                    time_ms=time_ms,
                    player_id=target.player_id,
                    message=f'Cleared ball by {actor_name}',
                )

    def _handle_base_zap(
        self,
        time_ms: int,
        code: str,
        actor: LivePlayerState,
        target_obj: LiveTargetState | None,
    ) -> None:
        """Handles base zap and destroy events with 8-second bundling."""
        target_id = target_obj.entity_id if target_obj else None
        target_name = self._colored_target(target_obj)
        entries = self._base_zaps_by_actor.setdefault(actor.player_id, [])

        matched: _BaseZapEntry | None = None
        for entry in reversed(entries):
            if entry.target_id == target_id:
                if (
                    not entry.destroyed
                    and time_ms - entry.last_time_ms
                    <= BASE_ZAP_BUNDLE_WINDOW_MS
                ):
                    matched = entry
                break

        if matched is not None:
            matched.zap_count += 1
            matched.last_time_ms = time_ms
            if code == SM5_EVENT_DESTROY_BASE:
                matched.destroyed = True
                desc = f'Destroyed base {target_name}'
            else:
                desc = f'{matched.zap_count}x Zapped base {target_name}'
            self._emit_update(
                time_ms=time_ms,
                player_id=actor.player_id,
                event_id=matched.event_id,
                message=desc,
            )
            return

        if code == SM5_EVENT_DESTROY_BASE:
            desc = f'Destroyed base {target_name}'
            destroyed = True
        else:
            desc = f'Zapped base {target_name}'
            destroyed = False

        eid = self._emit_new(
            time_ms=time_ms,
            player_id=actor.player_id,
            message=desc,
        )
        if eid is not None:
            entries.append(
                _BaseZapEntry(
                    event_id=eid,
                    target_id=target_id,
                    last_time_ms=time_ms,
                    zap_count=1,
                    destroyed=destroyed,
                )
            )

    def _detect_double_down(
        self,
        time_ms: int,
        code: str,
        target: LivePlayerState,
        prev_target_hp: int,
        prev_target_state: int,
    ) -> bool:
        """Tracks consecutive downing zaps within 1000ms for Double label."""
        was_down_before = prev_target_hp == 0 or prev_target_state in (2, 3)
        is_double = False
        info = self._down_zap_info.get(target.entity_id)
        if info is not None:
            if 0 <= time_ms - info.time_ms <= DOUBLE_DOWN_WINDOW_MS:
                info.count += 1
                if info.count == 2:
                    is_double = True
            else:
                del self._down_zap_info[target.entity_id]

        if not is_double and not was_down_before:
            is_downed_now = (
                code in (SM5_EVENT_DOWNED_OPPONENT, SM5_EVENT_DOWNED_TEAM)
                or target.hitpoints == 0
                or target.state in (2, 3)
            )
            if is_downed_now:
                self._down_zap_info[target.entity_id] = _DownZapInfo(
                    time_ms=time_ms, count=1
                )
        return is_double

    def _emit_zap_for_viewer(
        self,
        time_ms: int,
        code: str,
        viewer_id: int,
        actor_id: str,
        target: LivePlayerState,
        base_msg: str,
    ) -> None:
        """Formats HP boxes and bundles or emits a zap event for one viewer."""
        role_stats = lookup_role_stats(role_name=target.role)
        max_hp = role_stats.max_hp if role_stats is not None else 1
        team = self.game_state.teams.get(target.team_id)
        t_rgb = team.rgb if team else None

        last = self._last_zap_by_viewer.get(viewer_id)
        if (
            last is not None
            and last.event_type in _ZAP_EVENT_TYPES
            and last.actor_id == actor_id
            and last.target_id == target.entity_id
            and last.base_desc == base_msg
        ):
            last.zap_count += 1
            multiplied = insert_zap_multiplier(
                text=last.base_desc, count=last.zap_count
            )
            if max_hp > 1:
                boxes = format_hp_boxes(
                    hp=target.hitpoints, max_hp=max_hp, rgb=t_rgb
                )
                full_msg = f'{boxes} {multiplied}'
            else:
                full_msg = multiplied
            self._emit_update(
                time_ms=time_ms,
                player_id=viewer_id,
                event_id=last.event_id,
                message=full_msg,
            )
            return

        if max_hp > 1:
            boxes = format_hp_boxes(
                hp=target.hitpoints, max_hp=max_hp, rgb=t_rgb
            )
            full_msg = f'{boxes} {base_msg}'
        else:
            full_msg = base_msg

        eid = self._emit_new(
            time_ms=time_ms,
            player_id=viewer_id,
            message=full_msg,
            clear_zap_bundle=False,
        )
        if eid is not None:
            self._last_zap_by_viewer[viewer_id] = _ZapBundleEntry(
                event_id=eid,
                event_type=code,
                actor_id=actor_id,
                target_id=target.entity_id,
                base_desc=base_msg,
                zap_count=1,
            )

    def _handle_player_zap(
        self,
        time_ms: int,
        code: str,
        actor: LivePlayerState,
        target: LivePlayerState | None,
        prev_target_hp: int,
        prev_target_state: int,
    ) -> None:
        """Handles player-to-player zap events for actor and target."""
        if not target:
            return
        is_target_resettable = prev_target_state == 2
        is_double = self._detect_double_down(
            time_ms=time_ms,
            code=code,
            target=target,
            prev_target_hp=prev_target_hp,
            prev_target_state=prev_target_state,
        )

        same_team = actor.team_id == target.team_id
        actor_name = self._colored_player(actor)
        target_name = self._colored_player(target)

        actor_msg = (
            f'FRIENDLY zap {target_name}'
            if same_team
            else f'Zapped {target_name}'
        )
        target_msg = (
            f'FRIENDLY zap by {actor_name}'
            if same_team
            else f'Zapped by {actor_name}'
        )

        suffix = ''
        if is_target_resettable:
            suffix = ' (Reset)'
        elif is_double:
            suffix = ' (Double)'

        actor_base = f'{actor_msg}{suffix}'
        if target.role.strip().lower() == 'medic':
            actor_base = f'{actor_base} (MEDIC HIT)'
        target_base = f'{target_msg}{suffix}'

        self._emit_zap_for_viewer(
            time_ms=time_ms,
            code=code,
            viewer_id=actor.player_id,
            actor_id=actor.entity_id,
            target=target,
            base_msg=actor_base,
        )
        self._emit_zap_for_viewer(
            time_ms=time_ms,
            code=code,
            viewer_id=target.player_id,
            actor_id=actor.entity_id,
            target=target,
            base_msg=target_base,
        )

    def _handle_locking(
        self,
        time_ms: int,
        actor: LivePlayerState,
        target: LivePlayerState | None,
    ) -> None:
        """Handles missile lock events for actor and target."""
        actor_name = self._colored_player(actor)
        target_name = self._colored_player(target) if target else 'Unknown'
        same_team = target is not None and actor.team_id == target.team_id

        actor_msg = (
            f'FRIENDLY lock {target_name}'
            if same_team
            else f'Locking {target_name}'
        )
        actor_eid = self._emit_new(
            time_ms=time_ms,
            player_id=actor.player_id,
            message=actor_msg,
        )
        if actor_eid is not None:
            self._locks_by_viewer.setdefault(actor.player_id, []).append(
                _LockEntry(
                    event_id=actor_eid,
                    actor_id=actor.entity_id,
                    target_id=target.entity_id if target else None,
                )
            )

        if target:
            target_msg = (
                f'FRIENDLY lock by {actor_name}'
                if same_team
                else f'Locked by {actor_name}'
            )
            target_eid = self._emit_new(
                time_ms=time_ms,
                player_id=target.player_id,
                message=target_msg,
            )
            if target_eid is not None:
                self._locks_by_viewer.setdefault(target.player_id, []).append(
                    _LockEntry(
                        event_id=target_eid,
                        actor_id=actor.entity_id,
                        target_id=target.entity_id,
                    )
                )

    def _pop_lock(
        self,
        viewer_id: int,
        actor_id: str,
        target_id: str | None,
    ) -> _LockEntry | None:
        """Finds and removes the most recent matching missile lock entry."""
        locks = self._locks_by_viewer.get(viewer_id)
        if not locks:
            return None
        for idx in range(len(locks) - 1, -1, -1):
            entry = locks[idx]
            if entry.actor_id != actor_id:
                continue
            if target_id is None or entry.target_id == target_id:
                return locks.pop(idx)
        return None

    def _handle_missile_outcome(
        self,
        time_ms: int,
        code: str,
        actor: LivePlayerState,
        target_player: LivePlayerState | None,
        target_obj: LiveTargetState | None,
        prev_target_state: int,
    ) -> None:
        """Handles missile hit, miss, and base outcome follow-ups."""
        is_target_resettable = prev_target_state == 2
        actor_name = self._colored_player(actor)
        target_id = (
            target_player.entity_id
            if target_player
            else (target_obj.entity_id if target_obj else None)
        )

        # Actor message
        actor_msg: str | None = None
        if code in _MISSILE_PLAYER_HIT_TYPES and target_player:
            target_name = self._colored_player(target_player)
            same_team = actor.team_id == target_player.team_id
            actor_msg = (
                f'FRIENDLY missile {target_name}'
                if same_team
                else f'Missiled {target_name}'
            )
            if is_target_resettable:
                actor_msg = f'{actor_msg} (Reset)'
        elif code == SM5_EVENT_MISSILE_MISS:
            actor_msg = 'Missile MISSES'
        elif code == SM5_EVENT_MISSILE_BASE_MISS:
            actor_msg = f'Missile misses {self._colored_target(target_obj)}'
        elif code in (
            SM5_EVENT_MISSILE_BASE_DAMAGE,
            SM5_EVENT_MISSILE_BASE_DESTROY,
        ):
            actor_msg = f'Missiled base {self._colored_target(target_obj)}'

        actor_lock = self._pop_lock(
            viewer_id=actor.player_id,
            actor_id=actor.entity_id,
            target_id=target_id,
        )
        if actor_msg:
            if actor_lock is not None:
                self._emit_update(
                    time_ms=time_ms,
                    player_id=actor.player_id,
                    event_id=actor_lock.event_id,
                    message=actor_msg,
                )
            elif code != SM5_EVENT_MISSILE_BASE_MISS:
                self._emit_new(
                    time_ms=time_ms,
                    player_id=actor.player_id,
                    message=actor_msg,
                )

        # Target message (players only)
        if (
            not target_player
            and code == SM5_EVENT_MISSILE_MISS
            and actor_lock is not None
            and actor_lock.target_id
        ):
            target_player = self.game_state.get_player_by_entity(
                entity_id=actor_lock.target_id
            )
        if not target_player:
            return
        target_lock = self._pop_lock(
            viewer_id=target_player.player_id,
            actor_id=actor.entity_id,
            target_id=target_player.entity_id,
        )
        same_team = actor.team_id == target_player.team_id
        target_msg: str | None = None
        if code in _MISSILE_PLAYER_HIT_TYPES:
            target_msg = (
                f'FRIENDLY missile by {actor_name}'
                if same_team
                else f'Missiled by {actor_name}'
            )
            if is_target_resettable:
                target_msg = f'{target_msg} (Reset)'
        elif code == SM5_EVENT_MISSILE_MISS and target_lock is not None:
            target_msg = (
                f'FRIENDLY missile from {actor_name} MISSES'
                if same_team
                else f'Missile from {actor_name} MISSES'
            )

        if target_msg:
            if target_lock is not None:
                self._emit_update(
                    time_ms=time_ms,
                    player_id=target_player.player_id,
                    event_id=target_lock.event_id,
                    message=target_msg,
                )
            else:
                self._emit_new(
                    time_ms=time_ms,
                    player_id=target_player.player_id,
                    message=target_msg,
                )

    def _handle_resupply(
        self,
        time_ms: int,
        code: str,
        actor: LivePlayerState,
        target: LivePlayerState | None,
    ) -> None:
        """Handles single and double resupply events for giver and receiver."""
        if not target:
            return
        actor_name = self._colored_player(actor)
        target_name = self._colored_player(target)

        # 1. Receiver (target)
        if code == SM5_EVENT_RESUPPLY_AMMO:
            prev_other_rx = self._last_medic_resup_rx.get(target.player_id)
            if (
                prev_other_rx is not None
                and time_ms - prev_other_rx.time_ms <= DOUBLE_RESUPPLY_WINDOW_MS
            ):
                rx_msg = (
                    f'Double-resupply by {actor_name} and '
                    f'{prev_other_rx.actor_name}'
                )
                if prev_other_rx.event_id is not None:
                    self._emit_update(
                        time_ms=time_ms,
                        player_id=target.player_id,
                        event_id=prev_other_rx.event_id,
                        message=rx_msg,
                    )
                    rx_eid: int | None = prev_other_rx.event_id
                else:
                    rx_eid = self._emit_new(
                        time_ms=time_ms,
                        player_id=target.player_id,
                        message=rx_msg,
                    )
            else:
                rx_eid = self._emit_new(
                    time_ms=time_ms,
                    player_id=target.player_id,
                    message=f'Resupplied shots by {actor_name}',
                )
            self._last_ammo_resup_rx[target.player_id] = _ReceivedResupplyEntry(
                time_ms=time_ms,
                actor_name=actor_name,
                event_id=rx_eid,
            )
        else:
            prev_other_rx = self._last_ammo_resup_rx.get(target.player_id)
            if (
                prev_other_rx is not None
                and time_ms - prev_other_rx.time_ms <= DOUBLE_RESUPPLY_WINDOW_MS
            ):
                rx_msg = (
                    f'Double-resupply by {prev_other_rx.actor_name} '
                    f'and {actor_name}'
                )
                if prev_other_rx.event_id is not None:
                    self._emit_update(
                        time_ms=time_ms,
                        player_id=target.player_id,
                        event_id=prev_other_rx.event_id,
                        message=rx_msg,
                    )
                    rx_eid = prev_other_rx.event_id
                else:
                    rx_eid = self._emit_new(
                        time_ms=time_ms,
                        player_id=target.player_id,
                        message=rx_msg,
                    )
            else:
                rx_eid = self._emit_new(
                    time_ms=time_ms,
                    player_id=target.player_id,
                    message=f'Resupplied lives by {actor_name}',
                )
            self._last_medic_resup_rx[target.player_id] = (
                _ReceivedResupplyEntry(
                    time_ms=time_ms,
                    actor_name=actor_name,
                    event_id=rx_eid,
                )
            )

        # 2. Giver (actor) + upgrade any other recent giver for same target
        self._emit_given_resupply(
            time_ms=time_ms,
            code=code,
            actor=actor,
            target=target,
            target_name=target_name,
        )

    def _emit_given_resupply(
        self,
        time_ms: int,
        code: str,
        actor: LivePlayerState,
        target: LivePlayerState,
        target_name: str,
    ) -> None:
        """Emits giver resupply and upgrades recent partner resupply."""
        is_ammo = code == SM5_EVENT_RESUPPLY_AMMO
        own_map = (
            self._last_ammo_resup_tx if is_ammo else self._last_medic_resup_tx
        )
        other_map = (
            self._last_medic_resup_tx if is_ammo else self._last_ammo_resup_tx
        )
        label = 'shots' if is_ammo else 'lives'
        other_label = 'lives' if is_ammo else 'shots'

        other_recent: _GivenResupplyEntry | None = None
        for (giver_id, tid), entry in other_map.items():
            if (
                tid == target.player_id
                and giver_id != actor.player_id
                and time_ms - entry.time_ms <= DOUBLE_RESUPPLY_WINDOW_MS
            ):
                if other_recent is None or entry.time_ms > other_recent.time_ms:
                    other_recent = entry
                self._emit_update(
                    time_ms=time_ms,
                    player_id=giver_id,
                    event_id=entry.event_id,
                    message=(
                        f'DOUBLE resupplied {other_label} for '
                        f'{entry.target_name}'
                    ),
                )

        prefix = 'DOUBLE resupplied' if other_recent else 'Resupplied'
        tx_eid = self._emit_new(
            time_ms=time_ms,
            player_id=actor.player_id,
            message=f'{prefix} {label} for {target_name}',
        )
        if tx_eid is not None:
            own_map[(actor.player_id, target.player_id)] = _GivenResupplyEntry(
                time_ms=time_ms,
                event_id=tx_eid,
                resupply_type=code,
                target_name=target_name,
            )

    def _handle_boost(
        self,
        time_ms: int,
        code: str,
        actor: LivePlayerState,
    ) -> None:
        """Handles team ammo boost and life boost events."""
        is_ammo = code == SM5_EVENT_AMMO_BOOST
        actor_msg = 'Ammo-boosted team' if is_ammo else 'Life-boosted team'
        self._emit_new(
            time_ms=time_ms,
            player_id=actor.player_id,
            message=actor_msg,
        )

        actor_name = self._colored_player(actor)
        mate_msg = (
            f'Shot-boosted by {actor_name}'
            if is_ammo
            else f'Life-boosted by {actor_name}'
        )
        for mate in self.game_state.players.values():
            if (
                mate.team_id == actor.team_id
                and mate.player_id != actor.player_id
                and mate.can_receive_resupply(time_ms=time_ms)
            ):
                self._emit_new(
                    time_ms=time_ms,
                    player_id=mate.player_id,
                    message=mate_msg,
                )

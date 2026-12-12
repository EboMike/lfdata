"""Shared helpers for emitting important live game events.

This module centralizes important-event formatting and threshold checks
used by both TDF record ingestion (authoritative lives) and SM5 event
processing (fallback life tracking and role milestones).

Usage example:
    from lflive.important_events import emit_player_life_important_events

    emit_player_life_important_events(
        emitter=emitter,
        game_state=state,
        player=player,
        prev_lives=6,
        new_lives=5,
        time_ms=12000,
    )
"""

from lfdata.model.constants.role import LFRole
from lflive.constants import DATA_TYPE_PLAYER_HITPOINTS
from lflive.emitter import OutputEmitter, format_colored_name
from lflive.state.game_state import LiveGameState
from lflive.state.player_state import LivePlayerState

SM5_MEDIC_LIVES_MILESTONE: int = 5
_MEDIC_ROLE_NAME: str = LFRole.MEDIC.display_name.lower()


def lookup_role_stats(role_name: str) -> LFRole | None:
    """Looks up an `LFRole` enum entry by case-insensitive role name.

    Matches `LivePlayerState.role` strings against `LFRole.display_name`.

    Args:
        role_name: Role name string (e.g., 'commander', 'medic').

    Returns:
        LFRole | None: Matching `LFRole` enum member, or None if not found.

    Usage example:
        role = lookup_role_stats(role_name='medic')
    """
    normalized = role_name.strip().lower()
    for role in LFRole:
        if role.display_name.lower() == normalized:
            return role
    return None


def update_player_hitpoints(
    emitter: OutputEmitter | None,
    game_state: LiveGameState,
    player: LivePlayerState,
    new_hitpoints: int,
    time_ms: int,
) -> None:
    """Updates hitpoints for multi-HP roles and emits protocol updates.

    Only processes players whose role can have more than 1 hitpoint
    (Commander and Heavy). Skips recording or emitting if hitpoints did not
    change.

    Args:
        emitter: Optional OutputEmitter instance.
        game_state: Active LiveGameState container.
        player: Player state to update.
        new_hitpoints: Target hitpoints value.
        time_ms: Elapsed game time in milliseconds.

    Usage example:
        update_player_hitpoints(
            emitter=emitter,
            game_state=state,
            player=player,
            new_hitpoints=0,
            time_ms=5000,
        )
    """
    role_stats = lookup_role_stats(role_name=player.role)
    if role_stats is None or role_stats.max_hp <= 1:
        return
    clamped_hp = max(0, min(role_stats.max_hp, new_hitpoints))
    if player.hitpoints == clamped_hp:
        return
    player.hitpoints = clamped_hp
    game_state.record_change(
        time_ms,
        'player',
        player.player_id,
        'hitpoints',
        str(clamped_hp),
    )
    if emitter:
        emitter.emit(
            DATA_TYPE_PLAYER_HITPOINTS,
            time_ms,
            player.player_id,
            clamped_hp,
        )


def emit_player_life_important_events(
    emitter: OutputEmitter | None,
    game_state: LiveGameState,
    player: LivePlayerState,
    prev_lives: int,
    new_lives: int,
    time_ms: int,
) -> None:
    """Emits important events for elimination and Medic lives milestones.

    Compares previous and updated player life counts and emits protocol
    type 25 messages when a player reaches 0 lives or when a Medic crosses
    a multiple of 5 remaining lives.

    Args:
        emitter: Active OutputEmitter, or None if broadcasting is disabled.
        game_state: Active LiveGameState used to resolve team colors.
        player: Player whose life count changed.
        prev_lives: Life count before the update.
        new_lives: Life count after the update.
        time_ms: Elapsed game time in milliseconds.

    Usage example:
        emit_player_life_important_events(
            emitter=emitter,
            game_state=state,
            player=player,
            prev_lives=1,
            new_lives=0,
            time_ms=45000,
        )
    """
    if emitter is None:
        return

    team = game_state.teams.get(player.team_id)
    rgb = team.rgb if team else None
    colored = format_colored_name(name=player.name, rgb=rgb)

    if prev_lives > 0 and new_lives <= 0:
        role_stats = lookup_role_stats(role_name=player.role)
        role_name = (
            role_stats.display_name
            if role_stats is not None
            else player.role.strip()
        )
        prefix = f'{role_name} ' if role_name else ''
        emitter.emit_important_event(
            time_ms=time_ms,
            message=f'{prefix}{colored} eliminated',
            event_id=emitter.next_important_event_id(),
        )
        return

    if (
        player.role.lower() == _MEDIC_ROLE_NAME
        and 0 < new_lives < prev_lives
        and any(
            val % SM5_MEDIC_LIVES_MILESTONE == 0
            for val in range(new_lives, prev_lives)
        )
    ):
        msg = f'Medic {colored} has {new_lives} lives left'
        emitter.emit_important_event(
            time_ms=time_ms,
            message=msg,
            event_id=emitter.next_important_event_id(),
        )

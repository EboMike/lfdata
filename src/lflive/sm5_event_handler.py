"""Space Marines 5 (SM5) game event processor for lflive.

This module provides `SM5EventHandler`, which handles in-game SM5 actions
(powers, base destructions, combat zaps, missiles, resupplies, penalties) and
emits protocol events.

Usage example:
    from lflive.emitter import OutputEmitter
    from lflive.sm5_event_handler import SM5EventHandler
    from lflive.state.game_state import LiveGameState

    state = LiveGameState(game_type='SM5')
    emitter = OutputEmitter()
    handler = SM5EventHandler(game_state=state, emitter=emitter)
    handler.handle_event(1000, '0400', ['#P1'])
"""

from typing import TYPE_CHECKING

from lfdata.model.gametypes.sm5_constants import (
    SM5_BASE_CAPTURE_SCORE,
    SM5_BASE_CAPTURE_SPECIAL_POINTS,
    SM5_BEACON_CLAIM_SHOTS_LOST,
    SM5_LIVES_LOST_MISSILED,
    SM5_LIVES_LOST_ZAPPED,
    SM5_MAX_SPECIAL_POINTS,
    SM5_NUKE_LIVES_LOST,
    SM5_SCORE_NUKE_DETONATE,
    SM5_SPECIAL_POINTS_AMMO_BOOST,
    SM5_SPECIAL_POINTS_MEDIC_BOOST,
    SM5_SPECIAL_POINTS_MISSILE_ENEMY,
    SM5_SPECIAL_POINTS_NUKE,
    SM5_SPECIAL_POINTS_RAPID_FIRE,
    SM5_SPECIAL_POINTS_ZAP_ENEMY,
)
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
    SM5_EVENT_MISS_BASE,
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
    SM5_EVENT_SHOT_EMPTY,
    SM5_EVENT_WARBOT_ZAP,
)
from lfdata.model.gametypes.sm5_nuke_defense import (
    NukeDefenseEvent,
    NukeDefenseTracker,
    format_nuke_defense_text,
)
from lflive.constants import (
    DATA_TYPE_BASE_CAPTURED,
    DATA_TYPE_EVENT_SCROLLER,
    DATA_TYPE_MEDIC_HITS,
    DATA_TYPE_NUKES_ACTIVATED,
    DATA_TYPE_NUKES_DETONATED,
    DATA_TYPE_PLAYER_LIVES,
    DATA_TYPE_PLAYER_MISSILES,
    DATA_TYPE_PLAYER_SCORE,
    DATA_TYPE_PLAYER_SHOTS,
    DATA_TYPE_PLAYER_SPECIAL_POINTS,
    DATA_TYPE_PLAYER_STATE,
    DATA_TYPE_RAPID_FIRE_STATE,
    DATA_TYPE_TEAM_SCORE,
)
from lflive.emitter import OutputEmitter, format_colored_name
from lflive.important_events import (
    emit_player_life_important_events,
    lookup_role_stats,
    update_player_hitpoints,
)
from lflive.player_events import PlayerEventTracker
from lflive.state.game_state import LiveGameState
from lflive.state.player_state import LivePlayerState
from lflive.state.target_state import LiveTargetState

if TYPE_CHECKING:
    from lflive.ranking_manager import RankingManager


class SM5EventHandler:
    """Processes SM5-specific game events and emits protocol updates.

    Attributes:
        game_state: The active LiveGameState container.
        emitter: Optional OutputEmitter for consumer protocol events.
        ranking_manager: Optional RankingManager for ranking updates.
    """

    def __init__(
        self,
        game_state: LiveGameState,
        emitter: OutputEmitter | None = None,
        ranking_manager: 'RankingManager | None' = None,
    ) -> None:
        """Initializes the SM5 event handler.

        Args:
            game_state: Active LiveGameState instance.
            emitter: Optional OutputEmitter instance.
            ranking_manager: Optional RankingManager instance.
        """
        self.game_state = game_state
        self.emitter = emitter
        self.ranking_manager = ranking_manager
        self._active_nuke_event_ids: dict[int, int] = {}
        self._nuke_defense = NukeDefenseTracker()
        self._next_event_id_counter: int = 1
        self.player_events = PlayerEventTracker(
            game_state=game_state,
            emitter=emitter,
        )

    def reset(self) -> None:
        """Resets active power state trackers and sequential ID counters.

        Usage example:
            handler.reset()
        """
        self._active_nuke_event_ids.clear()
        self._nuke_defense.reset()
        self._next_event_id_counter = 1
        self.player_events.reset()

    def _allocate_event_id(self) -> int:
        """Allocates a sequential event ID from emitter or local counter.

        Returns:
            int: Sequential unique event identifier.
        """
        if self.emitter:
            return self.emitter.next_important_event_id()
        eid = self._next_event_id_counter
        self._next_event_id_counter += 1
        return eid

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

    def handle_event(
        self,
        time_ms: int,
        code: str,
        varies: list[str],
    ) -> None:
        """Dispatches an incoming SM5 event to its specific category handler.

        Args:
            time_ms: Elapsed game time in milliseconds.
            code: 4-character event code string.
            varies: Variable event arguments.

        Usage example:
            handler.handle_event(1000, '0400', ['#P1'])
        """
        if not varies:
            return
        actor = self.game_state.get_player_by_entity(entity_id=varies[0])
        if not actor:
            return

        if code in (
            SM5_EVENT_ACTIVATE_RAPID_FIRE,
            SM5_EVENT_DEACTIVATE_RAPID_FIRE,
            SM5_EVENT_ACTIVATE_NUKE,
            SM5_EVENT_DETONATE_NUKE,
        ):
            self._handle_powers(time_ms=time_ms, code=code, actor=actor)
        elif code in (SM5_EVENT_AMMO_BOOST, SM5_EVENT_LIFE_BOOST):
            self._handle_boost(time_ms=time_ms, code=code, actor=actor)
        elif code in (
            SM5_EVENT_DESTROY_BASE,
            SM5_EVENT_MISSILE_BASE_DESTROY,
            SM5_EVENT_BASE_AWARDED,
            SM5_EVENT_HIT_BASE,
            SM5_EVENT_MISSILE_BASE_DAMAGE,
        ):
            self._handle_bases(
                time_ms=time_ms, code=code, actor=actor, varies=varies
            )
        else:
            self._handle_combat(
                time_ms=time_ms, code=code, actor=actor, varies=varies
            )

    def _adjust_special_points(
        self,
        time_ms: int,
        actor: LivePlayerState,
        delta: int,
    ) -> None:
        """Updates actor special points and emits Commander nuke milestones.

        Args:
            time_ms: Elapsed game time in milliseconds.
            actor: Player whose special points changed.
            delta: Signed change in special points.
        """
        if delta > 0:
            role = actor.role.lower()
            if (
                actor.state == 4
                or role == 'heavy'
                or (role == 'scout' and actor.rapid_fire)
            ):
                return
            prev_sp = actor.special_points
            new_sp = min(SM5_MAX_SPECIAL_POINTS, prev_sp + delta)
            if new_sp == prev_sp:
                return
            actor.special_points = new_sp
            self.game_state.record_change(
                time_ms,
                'player',
                actor.player_id,
                'special_points',
                str(new_sp),
            )
            if not self.emitter:
                return
            self.emitter.emit(
                DATA_TYPE_PLAYER_SPECIAL_POINTS,
                time_ms,
                actor.player_id,
                new_sp,
            )
            if role == 'commander' and any(
                val % SM5_SPECIAL_POINTS_NUKE == 0
                for val in range(prev_sp + 1, new_sp + 1)
            ):
                nukes = new_sp // SM5_SPECIAL_POINTS_NUKE
                colored = self._colored_player(actor)
                msg = (
                    f'{colored} has a nuke'
                    if nukes == 1
                    else f'{colored} has {nukes} nukes'
                )
                self.emitter.emit_important_event(
                    time_ms=time_ms,
                    message=msg,
                    event_id=self._allocate_event_id(),
                )
        elif delta < 0:
            new_sp = max(0, actor.special_points + delta)
            actor.special_points = new_sp
            self.game_state.record_change(
                time_ms,
                'player',
                actor.player_id,
                'special_points',
                str(new_sp),
            )
            if self.emitter:
                self.emitter.emit(
                    DATA_TYPE_PLAYER_SPECIAL_POINTS,
                    time_ms,
                    actor.player_id,
                    new_sp,
                )

    def _apply_lives_delta(
        self,
        time_ms: int,
        player: LivePlayerState | None,
        delta: int,
    ) -> None:
        """Applies fallback life updates when record type 11 is absent.

        Args:
            time_ms: Elapsed game time in milliseconds.
            player: Player state to update, or None.
            delta: Signed change in lives.
        """
        if (
            not player
            or player.has_authoritative_lives
            or player.state == 4
            or player.lives <= 0
            or delta == 0
        ):
            return
        prev_lives = player.lives
        if delta < 0:
            new_lives = max(0, prev_lives + delta)
        else:
            role_stats = lookup_role_stats(role_name=player.role)
            if role_stats is None or role_stats.max_lives <= 0:
                return
            new_lives = min(role_stats.max_lives, prev_lives + delta)
        if new_lives == prev_lives:
            return
        player.lives = new_lives
        self.game_state.record_change(
            time_ms, 'player', player.player_id, 'lives', str(new_lives)
        )
        if self.emitter:
            self.emitter.emit(
                DATA_TYPE_PLAYER_LIVES,
                time_ms,
                player.player_id,
                new_lives,
            )
        emit_player_life_important_events(
            emitter=self.emitter,
            game_state=self.game_state,
            player=player,
            prev_lives=prev_lives,
            new_lives=new_lives,
            time_ms=time_ms,
        )
        if new_lives <= 0 and player.state != 4:
            player.state = 4
            player.down_by_resupply = False
            self.game_state.record_change(
                time_ms, 'player', player.player_id, 'state', '4'
            )
            if self.emitter:
                self.emitter.emit(
                    DATA_TYPE_PLAYER_STATE,
                    time_ms,
                    player.player_id,
                    4,
                    0,
                )
            update_player_hitpoints(
                emitter=self.emitter,
                game_state=self.game_state,
                player=player,
                new_hitpoints=0,
                time_ms=time_ms,
            )

    def _apply_shots_delta(
        self,
        time_ms: int,
        player: LivePlayerState | None,
        delta: int,
    ) -> None:
        """Applies fallback ammo updates when record type 12 is absent.

        Args:
            time_ms: Elapsed game time in milliseconds.
            player: Player state to update, or None.
            delta: Signed change in shots.
        """
        if (
            not player
            or self.game_state.has_authoritative_ammo
            or player.state == 4
            or player.lives <= 0
            or delta == 0
        ):
            return
        role_stats = lookup_role_stats(role_name=player.role)
        if role_stats is None or role_stats.max_shots <= 0:
            return
        prev_shots = player.shots
        if delta < 0:
            new_shots = max(0, prev_shots + delta)
        else:
            new_shots = min(role_stats.max_shots, prev_shots + delta)
        if new_shots == prev_shots:
            return
        player.shots = new_shots
        self.game_state.record_change(
            time_ms, 'player', player.player_id, 'shots', str(new_shots)
        )
        if self.emitter:
            self.emitter.emit(
                DATA_TYPE_PLAYER_SHOTS,
                time_ms,
                player.player_id,
                new_shots,
                player.shots_fired,
                player.shots_hit,
                player.get_accuracy_string(),
            )

    def _handle_boost(
        self,
        time_ms: int,
        code: str,
        actor: LivePlayerState,
    ) -> None:
        """Handles SM5 team ammo boost and life boost powers.

        Args:
            time_ms: Elapsed game time in milliseconds.
            code: Boost event code.
            actor: Player activating the boost.
        """
        if code == SM5_EVENT_AMMO_BOOST:
            self.player_events.handle_sm5_event(
                time_ms=time_ms,
                code=code,
                actor=actor,
                target_player=None,
                target_obj=None,
                prev_target_hp=0,
                prev_target_state=0,
            )
            self._adjust_special_points(
                time_ms=time_ms,
                actor=actor,
                delta=-SM5_SPECIAL_POINTS_AMMO_BOOST,
            )
            if self.emitter:
                self.emitter.emit(
                    DATA_TYPE_EVENT_SCROLLER,
                    time_ms,
                    f'{self._colored_player(actor)} activates ammo boost',
                )
            for mate in self.game_state.players.values():
                if (
                    mate.team_id == actor.team_id
                    and mate.player_id != actor.player_id
                    and mate.can_receive_resupply(time_ms=time_ms)
                ):
                    role_stats = lookup_role_stats(role_name=mate.role)
                    if role_stats is not None:
                        self._apply_shots_delta(
                            time_ms=time_ms,
                            player=mate,
                            delta=role_stats.ammo_shots_gain,
                        )
        elif code == SM5_EVENT_LIFE_BOOST:
            self.player_events.handle_sm5_event(
                time_ms=time_ms,
                code=code,
                actor=actor,
                target_player=None,
                target_obj=None,
                prev_target_hp=0,
                prev_target_state=0,
            )
            self._adjust_special_points(
                time_ms=time_ms,
                actor=actor,
                delta=-SM5_SPECIAL_POINTS_MEDIC_BOOST,
            )
            if self.emitter:
                self.emitter.emit(
                    DATA_TYPE_EVENT_SCROLLER,
                    time_ms,
                    f'{self._colored_player(actor)} activates life boost',
                )
            for mate in self.game_state.players.values():
                if (
                    mate.team_id == actor.team_id
                    and mate.player_id != actor.player_id
                ):
                    role_stats = lookup_role_stats(role_name=mate.role)
                    if role_stats is not None:
                        self._apply_lives_delta(
                            time_ms=time_ms,
                            player=mate,
                            delta=role_stats.medic_lives_gain,
                        )

    def _handle_powers(
        self,
        time_ms: int,
        code: str,
        actor: LivePlayerState,
    ) -> None:
        """Handles SM5 special powers (rapid fire and nukes)."""
        if code == SM5_EVENT_ACTIVATE_RAPID_FIRE:
            actor.rapid_fire = True
            self.game_state.record_change(
                time_ms, 'player', actor.player_id, 'rapid_fire', '1'
            )
            if self.emitter:
                self.emitter.emit(
                    DATA_TYPE_RAPID_FIRE_STATE, time_ms, actor.player_id, 1
                )
                self.emitter.emit(
                    DATA_TYPE_EVENT_SCROLLER,
                    time_ms,
                    f'{self._colored_player(actor)} activates rapid fire',
                )
            self._adjust_special_points(
                time_ms=time_ms,
                actor=actor,
                delta=-SM5_SPECIAL_POINTS_RAPID_FIRE,
            )
            self.player_events.handle_sm5_event(
                time_ms=time_ms,
                code=code,
                actor=actor,
                target_player=None,
                target_obj=None,
                prev_target_hp=0,
                prev_target_state=0,
            )
        elif code == SM5_EVENT_DEACTIVATE_RAPID_FIRE:
            actor.rapid_fire = False
            self.game_state.record_change(
                time_ms, 'player', actor.player_id, 'rapid_fire', '0'
            )
            if self.emitter:
                self.emitter.emit(
                    DATA_TYPE_RAPID_FIRE_STATE, time_ms, actor.player_id, 0
                )
        elif code == SM5_EVENT_ACTIVATE_NUKE:
            self._handle_nuke_activate(time_ms=time_ms, actor=actor)
        elif code == SM5_EVENT_DETONATE_NUKE:
            self._handle_nuke_detonate(time_ms=time_ms, actor=actor)

    def _handle_nuke_activate(
        self, time_ms: int, actor: LivePlayerState
    ) -> None:
        """Handles nuke power activation."""
        actor.special_points = max(
            0, actor.special_points - SM5_SPECIAL_POINTS_NUKE
        )
        actor.nukes_activated += 1
        self.game_state.record_change(
            time_ms,
            'player',
            actor.player_id,
            'special_points',
            str(actor.special_points),
        )
        if self.emitter:
            self.emitter.emit(
                DATA_TYPE_PLAYER_SPECIAL_POINTS,
                time_ms,
                actor.player_id,
                actor.special_points,
            )
            self.emitter.emit(
                DATA_TYPE_NUKES_ACTIVATED,
                time_ms,
                actor.player_id,
                actor.nukes_activated,
            )
            msg = f'{self._colored_player(actor)} activates nuke'
            self.emitter.emit(DATA_TYPE_EVENT_SCROLLER, time_ms, msg)
            event_id = self._allocate_event_id()
            self._active_nuke_event_ids[actor.player_id] = event_id
            self.emitter.emit_important_event(
                time_ms=time_ms,
                message=msg,
                event_id=event_id,
            )
        self._nuke_defense.on_nuke_activated(
            commander_id=actor.player_id,
            commander_team=actor.team_id,
        )

    def _handle_nuke_detonate(
        self, time_ms: int, actor: LivePlayerState
    ) -> None:
        """Handles nuke detonation."""
        actor.score += SM5_SCORE_NUKE_DETONATE
        actor.nukes_detonated += 1
        self.game_state.record_change(
            time_ms, 'player', actor.player_id, 'score', str(actor.score)
        )
        self.game_state.update_team_scores()
        defenses = self._nuke_defense.on_nuke_detonated(
            commander_id=actor.player_id
        )
        if self.emitter:
            self.emitter.emit(
                DATA_TYPE_PLAYER_SCORE, time_ms, actor.player_id, actor.score
            )
            self.emitter.emit(
                DATA_TYPE_NUKES_DETONATED,
                time_ms,
                actor.player_id,
                actor.nukes_detonated,
            )
            team = self.game_state.teams.get(actor.team_id)
            if team:
                self.emitter.emit(
                    DATA_TYPE_TEAM_SCORE, time_ms, team.team_id, team.score
                )
            msg = f'{self._colored_player(actor)} detonates nuke'
            self.emitter.emit(DATA_TYPE_EVENT_SCROLLER, time_ms, msg)
            event_id = self._active_nuke_event_ids.pop(actor.player_id, None)
            if event_id is None:
                event_id = self._allocate_event_id()
            self.emitter.emit_important_event(
                time_ms=time_ms,
                message=msg,
                event_id=event_id,
            )
            self._emit_nuke_defense_events(
                time_ms=time_ms,
                actor=actor,
                defenses=defenses,
            )
            self._cancel_enemy_nukes(time_ms=time_ms, nuking_actor=actor)

        # Record enemy medic lives taken by nuke and deduct fallback lives
        medic_nukes_added = 0
        affected_enemies: list[LivePlayerState] = []
        for enemy in self.game_state.players.values():
            if enemy.team_id != actor.team_id and enemy.lives > 0:
                affected_enemies.append(enemy)
                if enemy.role.lower() == 'medic':
                    medic_nukes_added += min(SM5_NUKE_LIVES_LOST, enemy.lives)
        if medic_nukes_added > 0:
            actor.medic_nukes += medic_nukes_added
            if self.emitter:
                self.emitter.emit(
                    DATA_TYPE_MEDIC_HITS,
                    time_ms,
                    actor.player_id,
                    actor.get_formatted_medic_hits(),
                )

        for enemy in affected_enemies:
            enemy.down_by_resupply = False
            if self.emitter and enemy.state in (2, 3):
                self.emitter.emit(
                    DATA_TYPE_PLAYER_STATE,
                    time_ms,
                    enemy.player_id,
                    enemy.state,
                    0,
                )
            update_player_hitpoints(
                emitter=self.emitter,
                game_state=self.game_state,
                player=enemy,
                new_hitpoints=0,
                time_ms=time_ms,
            )
            self._apply_lives_delta(
                time_ms=time_ms,
                player=enemy,
                delta=-SM5_NUKE_LIVES_LOST,
            )

        if self.ranking_manager:
            self.ranking_manager.update_rankings(time_ms=time_ms)

    def _emit_nuke_defense_events(
        self,
        time_ms: int,
        actor: LivePlayerState,
        defenses: list[NukeDefenseEvent],
    ) -> None:
        """Emits important events for defenses or preventions on a nuke.

        Args:
            time_ms: Elapsed game time in milliseconds.
            actor: Player state of the commander who detonated the nuke.
            defenses: Defense or prevention events recorded before detonation.
        """
        if not self.emitter:
            return
        cmd_name = self._colored_player(actor)
        for def_ev in defenses:
            att_id = (
                int(def_ev.attacker_id)
                if isinstance(def_ev.attacker_id, int)
                else 0
            )
            downer_id = (
                int(def_ev.downer_id)
                if isinstance(def_ev.downer_id, int)
                else 0
            )
            attacker = self.game_state.players.get(att_id)
            downer = self.game_state.players.get(downer_id)
            msg = format_nuke_defense_text(
                event=def_ev,
                commander_name=cmd_name,
                attacker_name=self._colored_player(attacker),
                downer_name=self._colored_player(downer),
            )
            self.emitter.emit_important_event(
                time_ms=time_ms,
                message=msg,
                event_id=self._allocate_event_id(),
            )

    def _cancel_nuke_with_reason(
        self,
        time_ms: int,
        player: LivePlayerState | None,
        reason_suffix: str,
    ) -> None:
        """Cancels a player's active nuke and updates its important event.

        Args:
            time_ms: Elapsed game time in milliseconds.
            player: Player whose active nuke is canceled, or None.
            reason_suffix: Suffix appended after player name possessive.
        """
        if player:
            self._nuke_defense.on_nuke_canceled(commander_id=player.player_id)
        if not player or player.player_id not in self._active_nuke_event_ids:
            return
        event_id = self._active_nuke_event_ids.pop(player.player_id)
        if not self.emitter:
            return
        cancel_msg = f"{self._colored_player(player)}'s {reason_suffix}"
        self.emitter.emit_important_event(
            time_ms=time_ms,
            message=cancel_msg,
            event_id=event_id,
        )

    def cancel_active_nukes_on_mission_end(self, time_ms: int) -> None:
        """Cancels any remaining active nukes when the mission ends.

        Args:
            time_ms: Elapsed game time in milliseconds.
        """
        for pid in list(self._active_nuke_event_ids):
            player = self.game_state.players.get(pid)
            self._cancel_nuke_with_reason(
                time_ms=time_ms,
                player=player,
                reason_suffix='nuke activated too late',
            )

    def _cancel_enemy_nukes(
        self,
        time_ms: int,
        nuking_actor: LivePlayerState,
    ) -> None:
        """Cancels in-flight active nukes belonging to opponent teams.

        Args:
            time_ms: Elapsed game time in milliseconds.
            nuking_actor: Player state of the commander detonating a nuke.
        """
        for other_pid in list(self._active_nuke_event_ids):
            other_player = self.game_state.players.get(other_pid)
            if other_player and other_player.team_id != nuking_actor.team_id:
                self._cancel_nuke_with_reason(
                    time_ms=time_ms,
                    player=other_player,
                    reason_suffix='nuke canceled by enemy nuke',
                )

    def _extract_target_entity_id(self, varies: list[str]) -> str | None:
        """Extracts the target entity ID from variable event arguments.

        In standard TDF streams, variable arguments for two-entity interactions
        follow the pattern [actor_id, action_text, target_id]. For compatibility
        with abbreviated test payloads, [actor_id, target_id] is also supported.

        Args:
            varies: Variable arguments list from TDF record type 4.

        Returns:
            str | None: The target entity ID string if present, else None.
        """
        if len(varies) >= 3:
            return varies[2].strip()
        if len(varies) == 2:
            candidate = varies[1].strip()
            if (
                candidate.startswith(('#', '@'))
                or candidate in self.game_state.players_by_entity
                or candidate in self.game_state.targets_by_entity
            ):
                return candidate
        return None

    def _handle_bases(
        self,
        time_ms: int,
        code: str,
        actor: LivePlayerState,
        varies: list[str],
    ) -> None:
        """Handles SM5 base hits and base destructions."""
        target_id = self._extract_target_entity_id(varies=varies)
        target = (
            self.game_state.get_target_by_entity(target_id)
            if target_id
            else None
        )
        target_pk = target.target_id if target else 1
        t_name = self._colored_target(target)
        act_name = self._colored_player(actor)

        if code in (SM5_EVENT_DESTROY_BASE, SM5_EVENT_HIT_BASE):
            self._record_shot(time_ms=time_ms, actor=actor, hit=True)
        elif code in (
            SM5_EVENT_MISSILE_BASE_DAMAGE,
            SM5_EVENT_MISSILE_BASE_DESTROY,
        ):
            self._record_missile(time_ms=time_ms, actor=actor, landed=True)

        if code in (
            SM5_EVENT_DESTROY_BASE,
            SM5_EVENT_MISSILE_BASE_DESTROY,
            SM5_EVENT_BASE_AWARDED,
        ):
            actor.score += SM5_BASE_CAPTURE_SCORE
            self.game_state.record_change(
                time_ms, 'player', actor.player_id, 'score', str(actor.score)
            )
            self.game_state.update_team_scores()
            if self.emitter:
                self.emitter.emit(
                    DATA_TYPE_BASE_CAPTURED, time_ms, actor.player_id, target_pk
                )
                self.emitter.emit(
                    DATA_TYPE_PLAYER_SCORE,
                    time_ms,
                    actor.player_id,
                    actor.score,
                )
                team = self.game_state.teams.get(actor.team_id)
                if team:
                    self.emitter.emit(
                        DATA_TYPE_TEAM_SCORE, time_ms, team.team_id, team.score
                    )
                verb = (
                    'is awarded'
                    if code == SM5_EVENT_BASE_AWARDED
                    else 'destroys'
                )
                self.emitter.emit(
                    DATA_TYPE_EVENT_SCROLLER,
                    time_ms,
                    f'{act_name} {verb} {t_name}',
                )
            self._adjust_special_points(
                time_ms=time_ms,
                actor=actor,
                delta=SM5_BASE_CAPTURE_SPECIAL_POINTS,
            )
            if self.ranking_manager:
                self.ranking_manager.update_rankings(time_ms=time_ms)
        elif code == SM5_EVENT_HIT_BASE and self.emitter:
            self.emitter.emit(
                DATA_TYPE_EVENT_SCROLLER,
                time_ms,
                f'{act_name} zaps {t_name}',
            )
        elif code == SM5_EVENT_MISSILE_BASE_DAMAGE and self.emitter:
            self.emitter.emit(
                DATA_TYPE_EVENT_SCROLLER,
                time_ms,
                f'{act_name} missiles {t_name}',
            )
        self.player_events.handle_sm5_event(
            time_ms=time_ms,
            code=code,
            actor=actor,
            target_player=None,
            target_obj=target,
            prev_target_hp=0,
            prev_target_state=0,
        )

    def _record_shot(
        self,
        time_ms: int,
        actor: LivePlayerState,
        hit: bool,
        count: int = 1,
        decrement_ammo: bool = True,
    ) -> None:
        """Records a fired shot and broadcasts updated stats.

        Args:
            time_ms: Elapsed game time in milliseconds.
            actor: Player state firing the shot.
            hit: True if the shot hit an entity, False if missed.
            count: Number of shots fired in this event (defaults to 1).
            decrement_ammo: Whether to decrement remaining computed ammo.
        """
        actor.shots_fired += count
        if hit:
            actor.shots_hit += 1
        if decrement_ammo and not self.game_state.has_authoritative_ammo:
            role_stats = lookup_role_stats(role_name=actor.role)
            if role_stats is not None and role_stats.max_shots > 0:
                new_shots = max(0, actor.shots - count)
                if new_shots != actor.shots:
                    actor.shots = new_shots
                    self.game_state.record_change(
                        time_ms,
                        'player',
                        actor.player_id,
                        'shots',
                        str(new_shots),
                    )
        if self.emitter:
            self.emitter.emit(
                DATA_TYPE_PLAYER_SHOTS,
                time_ms,
                actor.player_id,
                actor.shots,
                actor.shots_fired,
                actor.shots_hit,
                actor.get_accuracy_string(),
            )

    def _record_missile(
        self, time_ms: int, actor: LivePlayerState, landed: bool
    ) -> None:
        """Records a fired missile and broadcasts updated stats.

        Args:
            time_ms: Elapsed game time in milliseconds.
            actor: Player state firing the missile.
            landed: True if the missile hit an entity, False if missed.
        """
        actor.missiles_fired += 1
        if landed:
            actor.missiles_landed += 1
        if self.emitter:
            self.emitter.emit(
                DATA_TYPE_PLAYER_MISSILES,
                time_ms,
                actor.player_id,
                actor.missiles,
                actor.missiles_fired,
                actor.missiles_landed,
            )

    def _record_medic_hit(
        self,
        time_ms: int,
        actor: LivePlayerState,
        target: LivePlayerState | None,
        is_missile: bool,
    ) -> None:
        """Records hit against a medic and broadcasts updated stats.

        Args:
            time_ms: Elapsed game time in milliseconds.
            actor: Player state delivering the hit.
            target: Hit player state.
            is_missile: True if delivered by a missile, False if by zap.
        """
        if not target or target.role.lower() != 'medic':
            return
        inc = (2 if target.lives > 1 else 1) if is_missile else 1
        if target.team_id != actor.team_id:
            actor.enemy_medic_hits += inc
        else:
            actor.own_medic_hits += inc
        if self.emitter:
            self.emitter.emit(
                DATA_TYPE_MEDIC_HITS,
                time_ms,
                actor.player_id,
                actor.get_formatted_medic_hits(),
            )

    def _handle_combat(
        self,
        time_ms: int,
        code: str,
        actor: LivePlayerState,
        varies: list[str],
    ) -> None:
        """Handles SM5 zaps, missiles, resupplies, and penalties."""
        target_id = self._extract_target_entity_id(varies=varies)
        target = (
            self.game_state.get_player_by_entity(target_id)
            if target_id
            else None
        )
        prev_target_hp = target.hitpoints if target else 0
        prev_target_state = target.state if target else 0

        if code in (
            SM5_EVENT_DAMAGED_OPPONENT,
            SM5_EVENT_DOWNED_OPPONENT,
            SM5_EVENT_DAMAGED_TEAM,
            SM5_EVENT_DOWNED_TEAM,
        ):
            self._record_shot(time_ms=time_ms, actor=actor, hit=True)
            self._record_medic_hit(
                time_ms=time_ms, actor=actor, target=target, is_missile=False
            )
        elif code == SM5_EVENT_WARBOT_ZAP:
            self._record_shot(
                time_ms=time_ms,
                actor=actor,
                hit=True,
                decrement_ammo=False,
            )
            self._record_medic_hit(
                time_ms=time_ms, actor=actor, target=target, is_missile=False
            )
        elif code == SM5_EVENT_CLAIM_BEACON:
            self._record_shot(
                time_ms=time_ms,
                actor=actor,
                hit=True,
                count=SM5_BEACON_CLAIM_SHOTS_LOST,
            )
        elif code in (SM5_EVENT_MISS, SM5_EVENT_MISS_BASE):
            self._record_shot(time_ms=time_ms, actor=actor, hit=False)
        elif code == SM5_EVENT_SHOT_EMPTY:
            self._record_shot(
                time_ms=time_ms,
                actor=actor,
                hit=False,
                decrement_ammo=False,
            )
        elif code in (
            SM5_EVENT_MISSILE_DAMAGE_OPPONENT,
            SM5_EVENT_MISSILE_DOWN_OPPONENT,
            SM5_EVENT_MISSILE_DAMAGE_TEAM,
            SM5_EVENT_MISSILE_DOWN_TEAM,
        ):
            self._record_missile(time_ms=time_ms, actor=actor, landed=True)
            self._record_medic_hit(
                time_ms=time_ms, actor=actor, target=target, is_missile=True
            )
        elif code in (SM5_EVENT_MISSILE_MISS, SM5_EVENT_MISSILE_BASE_MISS):
            self._record_missile(time_ms=time_ms, actor=actor, landed=False)

        if code in (SM5_EVENT_DAMAGED_OPPONENT, SM5_EVENT_DOWNED_OPPONENT):
            self._adjust_special_points(
                time_ms=time_ms,
                actor=actor,
                delta=SM5_SPECIAL_POINTS_ZAP_ENEMY,
            )
        elif code in (
            SM5_EVENT_MISSILE_DAMAGE_OPPONENT,
            SM5_EVENT_MISSILE_DOWN_OPPONENT,
        ):
            self._adjust_special_points(
                time_ms=time_ms,
                actor=actor,
                delta=SM5_SPECIAL_POINTS_MISSILE_ENEMY,
            )

        if code in (SM5_EVENT_DAMAGED_OPPONENT, SM5_EVENT_DAMAGED_TEAM):
            if code == SM5_EVENT_DAMAGED_OPPONENT and actor and target:
                self._nuke_defense.on_player_zapped(
                    attacker_id=actor.player_id,
                    attacker_team=actor.team_id,
                    target_id=target.player_id,
                    target_team=target.team_id,
                )
            if target and target.state in (0, 2) and target.lives > 0:
                actor_stats = (
                    lookup_role_stats(role_name=actor.role) if actor else None
                )
                shot_strength = actor_stats.shot_strength if actor_stats else 1
                actor_stats = (
                    lookup_role_stats(role_name=actor.role) if actor else None
                )
                shot_strength = actor_stats.shot_strength if actor_stats else 1
                update_player_hitpoints(
                    emitter=self.emitter,
                    game_state=self.game_state,
                    player=target,
                    new_hitpoints=max(1, target.hitpoints - shot_strength),
                    time_ms=time_ms,
                )
        elif code in (SM5_EVENT_DOWNED_OPPONENT, SM5_EVENT_DOWNED_TEAM):
            self._check_nuke_cancel_on_down(
                time_ms=time_ms, actor=actor, target=target
            )
            if actor and target:
                self._nuke_defense.on_player_downed(
                    downer_id=actor.player_id,
                    downer_team=actor.team_id,
                    victim_id=target.player_id,
                    victim_team=target.team_id,
                )
            if target:
                target.down_by_resupply = False
                if self.emitter and target.state in (2, 3):
                    self.emitter.emit(
                        DATA_TYPE_PLAYER_STATE,
                        time_ms,
                        target.player_id,
                        target.state,
                        0,
                    )
                update_player_hitpoints(
                    emitter=self.emitter,
                    game_state=self.game_state,
                    player=target,
                    new_hitpoints=0,
                    time_ms=time_ms,
                )
            self._apply_lives_delta(
                time_ms=time_ms,
                player=target,
                delta=-SM5_LIVES_LOST_ZAPPED,
            )
        elif code in (
            SM5_EVENT_MISSILE_DOWN_OPPONENT,
            SM5_EVENT_MISSILE_DOWN_TEAM,
        ):
            self._check_nuke_cancel_on_down(
                time_ms=time_ms, actor=actor, target=target
            )
            if actor and target:
                self._nuke_defense.on_player_downed(
                    downer_id=actor.player_id,
                    downer_team=actor.team_id,
                    victim_id=target.player_id,
                    victim_team=target.team_id,
                )
            if target:
                target.down_by_resupply = False
                if self.emitter and target.state in (2, 3):
                    self.emitter.emit(
                        DATA_TYPE_PLAYER_STATE,
                        time_ms,
                        target.player_id,
                        target.state,
                        0,
                    )
                update_player_hitpoints(
                    emitter=self.emitter,
                    game_state=self.game_state,
                    player=target,
                    new_hitpoints=0,
                    time_ms=time_ms,
                )
            self._apply_lives_delta(
                time_ms=time_ms,
                player=target,
                delta=-SM5_LIVES_LOST_MISSILED,
            )
        elif code in (SM5_EVENT_RESUPPLY_AMMO, SM5_EVENT_RESUPPLY_LIVES):
            self._cancel_nuke_with_reason(
                time_ms=time_ms,
                player=target,
                reason_suffix='nuke canceled by own resup',
            )
            if target:
                target.down_by_resupply = True
                if self.emitter and target.state in (2, 3):
                    self.emitter.emit(
                        DATA_TYPE_PLAYER_STATE,
                        time_ms,
                        target.player_id,
                        target.state,
                        1,
                    )
            if target and target.rapid_fire:
                target.rapid_fire = False
                self.game_state.record_change(
                    time_ms, 'player', target.player_id, 'rapid_fire', '0'
                )
                if self.emitter:
                    self.emitter.emit(
                        DATA_TYPE_RAPID_FIRE_STATE,
                        time_ms,
                        target.player_id,
                        0,
                    )
            if code == SM5_EVENT_RESUPPLY_LIVES and target:
                role_stats = lookup_role_stats(role_name=target.role)
                if role_stats is not None:
                    self._apply_lives_delta(
                        time_ms=time_ms,
                        player=target,
                        delta=role_stats.medic_lives_gain,
                    )
            elif code == SM5_EVENT_RESUPPLY_AMMO and target:
                role_stats = lookup_role_stats(role_name=target.role)
                if role_stats is not None:
                    self._apply_shots_delta(
                        time_ms=time_ms,
                        player=target,
                        delta=role_stats.ammo_shots_gain,
                    )
        elif code == SM5_EVENT_PENALTY:
            actor.down_by_resupply = False
            if self.emitter and actor.state in (2, 3):
                self.emitter.emit(
                    DATA_TYPE_PLAYER_STATE,
                    time_ms,
                    actor.player_id,
                    actor.state,
                    0,
                )
            self._cancel_nuke_with_reason(
                time_ms=time_ms,
                player=actor,
                reason_suffix='nuke canceled',
            )

        if not self.emitter:
            return

        target_obj = (
            self.game_state.get_target_by_entity(target_id)
            if (not target and target_id)
            else None
        )
        self.player_events.handle_sm5_event(
            time_ms=time_ms,
            code=code,
            actor=actor,
            target_player=target,
            target_obj=target_obj,
            prev_target_hp=prev_target_hp,
            prev_target_state=prev_target_state,
        )

        act_name = self._colored_player(actor)
        if target:
            tar_name = self._colored_player(target)
        else:
            if target_obj:
                tar_name = self._colored_target(target_obj)
            else:
                tar_name = 'Unknown'

        if code == SM5_EVENT_DAMAGED_OPPONENT:
            self.emitter.emit(
                DATA_TYPE_EVENT_SCROLLER,
                time_ms,
                f'{act_name} zaps {tar_name}',
            )
        elif code == SM5_EVENT_DOWNED_OPPONENT:
            self.emitter.emit(
                DATA_TYPE_EVENT_SCROLLER,
                time_ms,
                f'{act_name} downs {tar_name}',
            )
        elif code == SM5_EVENT_DAMAGED_TEAM:
            self.emitter.emit(
                DATA_TYPE_EVENT_SCROLLER,
                time_ms,
                f'{act_name} zaps teammate {tar_name}',
            )
        elif code == SM5_EVENT_DOWNED_TEAM:
            self.emitter.emit(
                DATA_TYPE_EVENT_SCROLLER,
                time_ms,
                f'{act_name} downs teammate {tar_name}',
            )
        elif code == SM5_EVENT_MISSILE_DAMAGE_OPPONENT:
            self.emitter.emit(
                DATA_TYPE_EVENT_SCROLLER,
                time_ms,
                f'{act_name} missiles {tar_name}',
            )
        elif code == SM5_EVENT_MISSILE_DOWN_OPPONENT:
            self.emitter.emit(
                DATA_TYPE_EVENT_SCROLLER,
                time_ms,
                f'{act_name} downs {tar_name} with missile',
            )
        elif code == SM5_EVENT_MISSILE_DAMAGE_TEAM:
            self.emitter.emit(
                DATA_TYPE_EVENT_SCROLLER,
                time_ms,
                f'{act_name} missiles teammate {tar_name}',
            )
        elif code == SM5_EVENT_MISSILE_DOWN_TEAM:
            self.emitter.emit(
                DATA_TYPE_EVENT_SCROLLER,
                time_ms,
                f'{act_name} downs teammate {tar_name} with missile',
            )
        elif code == SM5_EVENT_RESUPPLY_AMMO:
            self.emitter.emit(
                DATA_TYPE_EVENT_SCROLLER,
                time_ms,
                f'{act_name} resupplies ammo to {tar_name}',
            )
        elif code == SM5_EVENT_RESUPPLY_LIVES:
            self.emitter.emit(
                DATA_TYPE_EVENT_SCROLLER,
                time_ms,
                f'{act_name} resupplies lives to {tar_name}',
            )
        elif code == SM5_EVENT_CLAIM_BEACON:
            self.emitter.emit(
                DATA_TYPE_EVENT_SCROLLER,
                time_ms,
                f'{act_name} claims a beacon',
            )
        elif code == SM5_EVENT_PENALTY:
            self.emitter.emit(
                DATA_TYPE_EVENT_SCROLLER,
                time_ms,
                f'{act_name} gets a penalty',
            )

    def _check_nuke_cancel_on_down(
        self,
        time_ms: int,
        actor: LivePlayerState,
        target: LivePlayerState | None,
    ) -> None:
        """Cancels an in-flight nuke if the target commander is downed.

        Args:
            time_ms: Elapsed game time in milliseconds.
            actor: Player state who downed the commander.
            target: Downed player state.
        """
        if not target:
            return
        self._cancel_nuke_with_reason(
            time_ms=time_ms,
            player=target,
            reason_suffix=f'nuke canceled by {self._colored_player(actor)}',
        )

"""Visual HUD elements generator for LF video frames.

This module precomputes replay snapshots and generates UI overlay elements
(player stats, scoreboards, event logs, downtime indicators, hit border
flashes, camera shakes) for rendering video frames.

Usage example:
    from lfdata.video.generator import VisualElementGenerator

    generator = VisualElementGenerator(game=game, player_name='EboMike')
    elements = generator.get_elements_at(time_ms=60000)
"""

from __future__ import annotations

import bisect
import dataclasses
import math
import random
import re
import jinja2


from lfdata.model import GameEvent, LFGame, LFRole
from lfdata.model.constants.time import (
    MS_PER_CENTISECOND,
    MS_PER_SECOND,
    SECONDS_PER_MINUTE,
    TimerMode,
)
from lfdata.model.gametypes.laserball_events import (
    LASERBALL_EVENT_BLOCK,
    LASERBALL_EVENT_CLEAR,
    LASERBALL_EVENT_GOAL,
    LASERBALL_EVENT_PASS,
    LASERBALL_EVENT_ROUND_END,
    LASERBALL_EVENT_ROUND_START,
    LASERBALL_EVENT_STEAL,
)
from lfdata.model.gametypes.sm5_constants import SM5_SPECIAL_POINTS_NUKE
from lfdata.model.gametypes.sm5_events import (
    SM5_EVENT_ACTIVATE_NUKE,
    SM5_EVENT_ACTIVATE_RAPID_FIRE,
    SM5_EVENT_AMMO_BOOST,
    SM5_EVENT_DAMAGED_OPPONENT,
    SM5_EVENT_DAMAGED_TEAM,
    SM5_EVENT_DESTROY_BASE,
    SM5_EVENT_DETONATE_NUKE,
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
    SM5_EVENT_MISSION_END,
    SM5_EVENT_NUKE_CANCEL,
    SM5_EVENT_PENALTY,
    SM5_EVENT_RESUPPLY_AMMO,
    SM5_EVENT_RESUPPLY_LIVES,
)
from lfdata.model.gametypes.sm5_nuke_defense import (
    NukeDefenseEvent,
    NukeDefenseTracker,
    format_nuke_defense_segments,
)
from lfdata.replay import LFReplaySystem
from lfdata.replay.state import LFReplayPlayerState, LFReplayTeamState
from lfdata.video.cache import ReplayCachePayload, ReplaySnapshotCache
from lfdata.video.constants import (
    BASE_ZAP_BUNDLE_WINDOW_MS,
    DEFAULT_BALL_INDICATOR_SPEED,
    DEFAULT_EXTRA_FOOTAGE_MS,
    DEFAULT_FADE_DURATION_S,
    DEFAULT_PREGAME_DELAY_MS,
    MOMENTUM_DEFAULT_TEAM1_COLOR_HEX,
    MOMENTUM_DEFAULT_TEAM2_COLOR_HEX,
    MOMENTUM_SCALE_LINEAR,
    MOMENTUM_SCALE_LOGARITHMIC,
)
from lfdata.video.downtime import DowntimeAnalyzer, DowntimeParameters
from lfdata.video.element import (
    LFCameraShake,
    LFEventLogEntry,
    LFHitBorderInstance,
    LFMomentumData,
    LFMomentumPoint,
    LFMultilineSlot,
    LFNukeInterval,
    LFPlayerEventLogEntry,
    LFPlayerEventUpdate,
    LFScoreboardData,
    LFScoreboardPlayerData,
    LFScoreboardTeamData,
    LFScoreboardTeamTotals,
    UIElement,
    UIElementStyle,
)
from lfdata.video.helpers import (
    DEFAULT_CONFIG,
    LFTeamTransition,
    _merge_configs,
    apply_animation,
    get_fade_alpha,
    get_visual_rank,
    resolve_animated_value,
    resolve_config_dict,
    resolve_event_segments,
)


@dataclasses.dataclass
class LFResupplyTracker:
    """Tracks the last resupply event timestamp and actor name.

    Attributes:
        time_ms: Millisecond timestamp offset of the resupply event.
        actor_name: Codename string of the player who resupplied.
    """

    time_ms: int
    actor_name: str


def _clean_key_name(name: str) -> str:
    """Removes non-alphanumeric characters from a string.

    Args:
        name: Input string.

    Returns:
        Cleaned alphanumeric string.
    """
    return ''.join(c for c in name if c.isalnum())


def _normalize_player_name(name: str) -> str:
    """Normalizes a player name by removing whitespaces and special characters.

    Args:
        name: The player name to normalize.

    Returns:
        str: The normalized alphanumeric lowercase string.
    """
    name = name.lower()
    name = name.replace('&nbsp;', '')
    return ''.join(c for c in name if c.isalnum())


class VisualElementGenerator:
    """HUD visual element generator for frame-by-frame video layout composition.

    Attributes:
        game: Input LFGame data model instance.
        player_name: Optional focused player codename string.
        entity_id: Optional focused player entity ID string.
        entity_names: Dictionary mapping entity IDs to codename strings.
        config: Merged video layout configuration dictionary.
        snapshots: List of precomputed replay state snapshot tuples.
        event_log: List of global LFEventLogEntry entries.
        player_event_log: List of focused player LFPlayerEventLogEntry
            entries.
        team_transitions: Dictionary mapping team index to rank transition
            lists.
        game_ended_at_ms: Optional timestamp in milliseconds when game ended.
        current_time_ms: Active frame timestamp in milliseconds.
        current_variables: Dictionary of resolved template variable strings.
        camera_shakes: List of LFCameraShake effect instances.
        nuke_flashes: List of nuke flash timestamps in milliseconds.
        missile_flashes_ms: List of missile hit flash timestamps in
            milliseconds.
        hit_borders: List of LFHitBorderInstance effect entries.
    """

    def __init__(
        self,
        game: LFGame,
        player_name: str | None = None,
        config: dict[str, object] | None = None,
        cache: ReplaySnapshotCache | None = None,
        use_cache: bool = True,
    ) -> None:
        """Initializes the HUD element generator.

        Args:
            game: The LFGame data object.
            player_name: The codename of the player to focus the HUD on,
                or None.
            config: Optional configuration override dictionary.
            cache: Optional ReplaySnapshotCache disk cache manager.
            use_cache: Whether to load and save precomputed replay to disk.
        """
        self.game = game
        self.player_name = player_name
        self.cache = cache or ReplaySnapshotCache()
        self.use_cache = use_cache
        self.entity_id = self._find_player_entity_id()
        self.entity_names = {e.entity_id: e.desc for e in game.entities}

        if config is None:
            self.config = DEFAULT_CONFIG.copy()
        else:
            self.config = _merge_configs(DEFAULT_CONFIG, config)

        if self.player_name:
            self.config['player_name'] = self.player_name

        self.snapshots: list[
            tuple[
                int,
                dict[str, LFReplayPlayerState],
                dict[int, LFReplayTeamState],
            ]
        ] = []
        self._snapshot_times: list[int] = []
        self.event_log: list[LFEventLogEntry] = []
        self.player_event_log: list[LFPlayerEventLogEntry] = []
        self._last_ammo_resup: LFResupplyTracker | None = None
        self._last_medic_resup: LFResupplyTracker | None = None
        self._last_ammo_resup_by_me: dict[str, int] = {}
        self._last_medic_resup_by_me: dict[str, int] = {}
        self._last_ammo_resup_by_other: dict[str, int] = {}
        self._last_medic_resup_by_other: dict[str, int] = {}
        self._down_zap_info: dict[str, tuple[int, int]] = {}
        self._nuke_defense = NukeDefenseTracker()
        self.team_transitions: dict[int, list[LFTeamTransition]] = {}
        self.game_ended_at_ms: int | None = None
        self.current_time_ms: int = 0

        self._jinja_env = jinja2.Environment()
        self._jinja_cache: dict[
            tuple[str, frozenset[tuple[str, str]]], str
        ] = {}
        self.current_variables: dict[str, str] = {}

        self.camera_shakes: list[LFCameraShake] = []
        self.nuke_flashes: list[int] = []
        self.missile_flashes_ms: list[int] = []
        self.hit_borders: list[LFHitBorderInstance] = []
        self.downtime_params: DowntimeParameters = DowntimeParameters()
        self.momentum_history: list[LFMomentumPoint] = []
        self.momentum_max_abs_diff: int = 0
        self._precompute_replay()

    def _find_player_entity_id(self) -> str | None:
        """Finds the entity ID matching the player codename.

        Returns:
            str | None: The entity ID if found, otherwise None.
        """
        if not self.player_name:
            return None
        norm_search = _normalize_player_name(self.player_name)
        for entity in self.game.entities:
            if entity.type == 'player':
                if _normalize_player_name(entity.desc) == norm_search:
                    self.player_name = entity.desc
                    return entity.entity_id
        return None

    def _copy_player_state(self, p: LFReplayPlayerState) -> LFReplayPlayerState:
        """Deep-copies essential fields of a player state.

        Args:
            p: The source player state.

        Returns:
            LFReplayPlayerState: The cloned player state.
        """
        new_p = LFReplayPlayerState(
            p.entity_id,
            p.role,
            p.team_index,
            state_history=p.state_history,
            lives_history=p.lives_history,
            has_authoritative_lives=p.has_authoritative_lives,
            ammo_history=p.ammo_history,
            has_authoritative_ammo=p.has_authoritative_ammo,
            missiles_history=p.missiles_history,
            has_authoritative_missiles=p.has_authoritative_missiles,
        )
        new_p.lives = p.lives
        new_p.shots = p.shots
        new_p.missiles = p.missiles
        new_p.score = p.score
        new_p.special_points = p.special_points
        new_p.max_hp = p.max_hp
        new_p.hp = p.hp
        new_p.downtime_ends_at_ms = p.downtime_ends_at_ms
        new_p.resettable_starts_at_ms = p.resettable_starts_at_ms
        new_p.just_went_down_at_ms = p.just_went_down_at_ms
        new_p._last_authoritative_state = p._last_authoritative_state
        new_p._resettable_replenished = p._resettable_replenished
        new_p.captured_bases = set(p.captured_bases)
        new_p.has_rapid_fire = p.has_rapid_fire
        new_p.nukes_activated = p.nukes_activated
        new_p.nukes_detonated = p.nukes_detonated
        new_p.nuke_cancels = p.nuke_cancels
        new_p.own_nuke_cancels = p.own_nuke_cancels
        new_p.penalties = p.penalties
        new_p.times_zapped = p.times_zapped
        new_p.times_zapped_opponents = p.times_zapped_opponents
        new_p.shots_fired = p.shots_fired
        new_p.shots_hit = p.shots_hit
        new_p.missiles_fired = p.missiles_fired
        new_p.missiles_hit = p.missiles_hit
        new_p.medic_hits = p.medic_hits
        new_p.own_medic_hits = p.own_medic_hits
        new_p.medic_nukes = p.medic_nukes
        new_p.goals = p.goals
        new_p.assists = p.assists
        new_p.steals = p.steals
        new_p.clears = p.clears
        new_p.blocks = p.blocks
        new_p.passes = p.passes
        new_p.times_blocked = p.times_blocked
        new_p.has_ball = p.has_ball
        return new_p

    def _copy_team_state(self, t: LFReplayTeamState) -> LFReplayTeamState:
        """Deep-copies essential fields of a team state.

        Args:
            t: The source team state.

        Returns:
            LFReplayTeamState: The cloned team state.
        """
        new_t = LFReplayTeamState(t.team_index, t.name, t.color_rgb)
        new_t.score = t.score
        new_t.ranking = t.ranking
        return new_t

    def _log_eliminated_teams(
        self,
        replay: LFReplaySystem,
        event_time_ms: int,
        eliminated_teams: set[int],
    ) -> None:
        """Checks for newly eliminated teams and adds an event log entry.

        Args:
            replay: The replay system instance.
            event_time_ms: The current event timestamp in milliseconds.
            eliminated_teams: The set of already eliminated team indices.
        """
        active_teams = {
            p.team_index for p in replay.game_state.players.values()
        }
        for team_idx in active_teams:
            if team_idx not in eliminated_teams:
                team_players = [
                    p
                    for p in replay.game_state.players.values()
                    if p.team_index == team_idx
                ]
                if team_players and all(
                    p.is_eliminated() for p in team_players
                ):
                    eliminated_teams.add(team_idx)
                    team_name = replay.game_state.teams[team_idx].name
                    self.event_log.append(
                        LFEventLogEntry(
                            time=event_time_ms,
                            desc=f'Team {team_name} Eliminated',
                            is_important=False,
                            actor_id=None,
                            target_id=None,
                            segments=[(f'Team {team_name} Eliminated', None)],
                        )
                    )

    def _track_rank_transitions(
        self,
        replay: LFReplaySystem,
        event_time_ms: int,
        team_ranks: dict[int, int],
        last_trans_time_ms: dict[int, int],
        visual_rank_at_last_trans: dict[int, float],
    ) -> None:
        """Tracks visual rank changes for each team and updates transitions
        list.

        Args:
            replay: The replay system instance.
            event_time_ms: The current event timestamp in milliseconds.
            team_ranks: Dictionary mapping team ID to its current rank.
            last_trans_time_ms: Dictionary mapping team ID to last transition.
            visual_rank_at_last_trans: Dictionary mapping team ID to its rank.
        """
        anim = self.config.get('animation', 'ease-in-out')
        for tid, t in replay.game_state.teams.items():
            if t.ranking != team_ranks[tid]:
                t_last_ms = last_trans_time_ms[tid]
                v_last = visual_rank_at_last_trans[tid]
                target_last = team_ranks[tid]

                elapsed_ms = event_time_ms - t_last_ms
                if elapsed_ms < 1000:
                    p = elapsed_ms / 1000.0
                    p_anim = apply_animation(p, anim)
                    v_curr = v_last + (target_last - v_last) * p_anim
                else:
                    v_curr = float(target_last)

                self.team_transitions[tid].append(
                    LFTeamTransition(
                        event_time_ms=event_time_ms,
                        visual_rank=v_curr,
                        ranking=t.ranking,
                    )
                )
                last_trans_time_ms[tid] = event_time_ms
                visual_rank_at_last_trans[tid] = v_curr
                team_ranks[tid] = t.ranking

    def _init_precompute(
        self, replay: LFReplaySystem
    ) -> tuple[dict[int, int], dict[int, int], dict[int, float], set[int]]:
        """Initializes data structures and first snapshot for precomputation.

        Args:
            replay: The LFReplaySystem.

        Returns:
            tuple[dict[int, int], dict[int, int], dict[int, float], set[int]]:
                Initial team ranks, last transition times, visual ranks,
                and eliminated teams set.
        """
        self.snapshots.append(
            (
                0,
                {
                    pid: self._copy_player_state(p)
                    for pid, p in replay.game_state.players.items()
                },
                {
                    tid: self._copy_team_state(t)
                    for tid, t in replay.game_state.teams.items()
                },
            )
        )

        team_ranks = {
            tid: t.ranking for tid, t in replay.game_state.teams.items()
        }
        self.team_transitions = {tid: [] for tid in team_ranks}
        last_trans_time_ms = {tid: 0 for tid in team_ranks}
        visual_rank_at_last_trans = {
            tid: float(t.ranking) for tid, t in replay.game_state.teams.items()
        }
        eliminated_teams: set[int] = set()
        return (
            team_ranks,
            last_trans_time_ms,
            visual_rank_at_last_trans,
            eliminated_teams,
        )

    def _process_replay_events(
        self,
        replay: LFReplaySystem,
        sorted_events: list[GameEvent],
        team_ranks: dict[int, int],
        last_trans_time_ms: dict[int, int],
        visual_rank_at_last_trans: dict[int, float],
        eliminated_teams: set[int],
    ) -> None:
        """Processes the list of events to build replay snapshots.

        Args:
            replay: The LFReplaySystem.
            sorted_events: Sorted game events.
            team_ranks: Current ranking of teams.
            last_trans_time_ms: Last transition times in milliseconds.
            visual_rank_at_last_trans: Visual rank at last transition.
            eliminated_teams: Set of team indices already eliminated.
        """
        self._down_zap_info.clear()
        self._nuke_defense.reset()
        for event in sorted_events:
            for player in replay.game_state.players.values():
                player.update_downtime(event.time)

            resettable_player_ids = {
                pid
                for pid, p in replay.game_state.players.items()
                if p.is_resettable(event.time)
            }

            desc = replay._dispatch_event(event)
            replay.game_state.update_team_scores_and_rankings()

            self._log_eliminated_teams(replay, event.time, eliminated_teams)

            self.snapshots.append(
                (
                    event.time,
                    {
                        pid: self._copy_player_state(p)
                        for pid, p in replay.game_state.players.items()
                    },
                    {
                        tid: self._copy_team_state(t)
                        for tid, t in replay.game_state.teams.items()
                    },
                )
            )

            if self.game.is_laserball:
                is_important = event.event_type in (
                    LASERBALL_EVENT_GOAL,
                    LASERBALL_EVENT_ROUND_START,
                    LASERBALL_EVENT_ROUND_END,
                )
                if event.event_type == LASERBALL_EVENT_ROUND_START:
                    desc = 'ROUND STARTS'
                elif event.event_type == LASERBALL_EVENT_ROUND_END:
                    desc = 'ROUND END'
                elif event.event_type == LASERBALL_EVENT_GOAL:
                    actor_name = self.entity_names.get(
                        event.actor_entity_id or '',
                        event.actor_entity_id or '',
                    )
                    desc = f'{actor_name} scored a goal'
            else:
                is_important = event.event_type in (
                    SM5_EVENT_ACTIVATE_NUKE,
                    SM5_EVENT_DETONATE_NUKE,
                    SM5_EVENT_NUKE_CANCEL,
                )
            if desc and 'misses' not in desc:
                self.event_log.append(
                    LFEventLogEntry(
                        time=event.time,
                        desc=desc,
                        is_important=is_important,
                        actor_id=event.actor_entity_id,
                        target_id=event.target_entity_id,
                    )
                )

            if not self.game.is_laserball:
                self._process_nuke_defense_event(
                    event=event,
                    replay=replay,
                )

            self._process_hud_event_triggers(
                event=event,
                replay=replay,
                desc=desc,
                resettable_player_ids=resettable_player_ids,
            )

            self._track_rank_transitions(
                replay=replay,
                event_time_ms=event.time,
                team_ranks=team_ranks,
                last_trans_time_ms=last_trans_time_ms,
                visual_rank_at_last_trans=visual_rank_at_last_trans,
            )
            if event.event_type == SM5_EVENT_MISSION_END:
                replay.game_ended_at_ms = event.time
                break

    def _append_nuke_defense_log_entry(
        self,
        time_ms: int,
        defense_event: NukeDefenseEvent,
    ) -> None:
        """Appends a formatted nuke defense important event entry.

        Args:
            time_ms: Nuke detonation timestamp in milliseconds.
            defense_event: Resolved nuke defense or prevention event.
        """
        cmd_id = str(defense_event.commander_id)
        att_id = str(defense_event.attacker_id)
        downer_id = str(defense_event.downer_id)
        cmd_name = self.entity_names.get(cmd_id, cmd_id)
        att_name = self.entity_names.get(att_id, att_id)
        downer_name = self.entity_names.get(downer_id, downer_id)
        segments = format_nuke_defense_segments(
            event=defense_event,
            commander_name=cmd_name,
            attacker_name=att_name,
            downer_name=downer_name,
        )
        self.event_log.append(
            LFEventLogEntry(
                time=time_ms,
                desc=''.join(text for text, _ in segments),
                is_important=True,
                actor_id=downer_id,
                target_id=att_id,
                segments=segments,
            )
        )

    def _process_nuke_defense_event(
        self,
        event: GameEvent,
        replay: LFReplaySystem,
    ) -> None:
        """Tracks active nukes and emits defense or prevention log entries.

        Updates `NukeDefenseTracker` for SM5 nuke activations, enemy zaps,
        attacker downs, cancellations, and detonations, appending important
        global HUD messages when a defended nuke detonates.

        Args:
            event: The chronologically processed game event.
            replay: Active replay system containing player team mappings.
        """
        et = event.event_type
        players = replay.game_state.players
        actor_id = event.actor_entity_id
        target_id = event.target_entity_id

        if et == SM5_EVENT_ACTIVATE_NUKE and actor_id:
            actor = players.get(actor_id)
            if actor is not None:
                self._nuke_defense.on_nuke_activated(
                    commander_id=actor_id,
                    commander_team=actor.team_index,
                )
        elif et == SM5_EVENT_NUKE_CANCEL and actor_id:
            self._nuke_defense.on_nuke_canceled(commander_id=actor_id)
        elif et == SM5_EVENT_DAMAGED_OPPONENT and actor_id and target_id:
            actor = players.get(actor_id)
            target = players.get(target_id)
            if actor is not None and target is not None:
                self._nuke_defense.on_player_zapped(
                    attacker_id=actor_id,
                    attacker_team=actor.team_index,
                    target_id=target_id,
                    target_team=target.team_index,
                )
        elif (
            et
            in (
                SM5_EVENT_DOWNED_OPPONENT,
                SM5_EVENT_DOWNED_TEAM,
                SM5_EVENT_MISSILE_DOWN_OPPONENT,
                SM5_EVENT_MISSILE_DOWN_TEAM,
            )
            and actor_id
            and target_id
        ):
            actor = players.get(actor_id)
            target = players.get(target_id)
            if actor is not None and target is not None:
                self._nuke_defense.on_player_downed(
                    downer_id=actor_id,
                    downer_team=actor.team_index,
                    victim_id=target_id,
                    victim_team=target.team_index,
                )
        elif et == SM5_EVENT_DETONATE_NUKE and actor_id:
            for def_ev in self._nuke_defense.on_nuke_detonated(
                commander_id=actor_id
            ):
                self._append_nuke_defense_log_entry(
                    time_ms=event.time,
                    defense_event=def_ev,
                )

    def _precompute_replay(self) -> None:
        """Runs simulation once, caching snapshots and transition times."""
        raw_pregame = self.config.get(
            'pregame_delay_ms', DEFAULT_PREGAME_DELAY_MS
        )
        pregame_delay_ms = (
            int(raw_pregame)
            if isinstance(raw_pregame, (int, float, str))
            else DEFAULT_PREGAME_DELAY_MS
        )
        if self.use_cache and self.cache.enabled:
            payload = self.cache.load(
                game=self.game,
                player_name=self.player_name,
                pregame_delay_ms=pregame_delay_ms,
            )
            if payload is not None:
                self.snapshots = payload.snapshots
                self._snapshot_times = payload.snapshot_times
                self.event_log = payload.event_log
                self.player_event_log = payload.player_event_log
                self.team_transitions = payload.team_transitions
                self.game_ended_at_ms = payload.game_ended_at_ms
                self.nuke_intervals = payload.nuke_intervals
                self.camera_shakes = payload.camera_shakes
                self.nuke_flashes = payload.nuke_flashes
                self.missile_flashes_ms = payload.missile_flashes_ms
                self.hit_borders = payload.hit_borders
                self.downtime_params = payload.downtime_params
                self._compute_momentum_history()
                return

        replay = LFReplaySystem(self.game)
        (
            team_ranks,
            last_trans_time_ms,
            visual_rank_at_last_trans,
            eliminated_teams,
        ) = self._init_precompute(replay)

        sorted_events = sorted(self.game.events, key=lambda e: e.time)
        self._process_replay_events(
            replay=replay,
            sorted_events=sorted_events,
            team_ranks=team_ranks,
            last_trans_time_ms=last_trans_time_ms,
            visual_rank_at_last_trans=visual_rank_at_last_trans,
            eliminated_teams=eliminated_teams,
        )

        self.game_ended_at_ms = replay.game_ended_at_ms
        self._snapshot_times = [snap[0] for snap in self.snapshots]
        self._compute_momentum_history()
        self._precompute_nuke_intervals(sorted_events)
        self._detect_camera_shakes()
        self._detect_hit_borders()
        self.downtime_params = DowntimeAnalyzer().analyze(game=self.game)

        if self.use_cache and self.cache.enabled:
            new_payload = ReplayCachePayload(
                snapshots=self.snapshots,
                snapshot_times=self._snapshot_times,
                event_log=self.event_log,
                player_event_log=self.player_event_log,
                team_transitions=self.team_transitions,
                game_ended_at_ms=self.game_ended_at_ms,
                nuke_intervals=self.nuke_intervals,
                camera_shakes=self.camera_shakes,
                nuke_flashes=self.nuke_flashes,
                missile_flashes_ms=self.missile_flashes_ms,
                hit_borders=self.hit_borders,
                downtime_params=self.downtime_params,
            )
            self.cache.save(
                game=self.game,
                payload=new_payload,
                player_name=self.player_name,
                pregame_delay_ms=pregame_delay_ms,
            )

    def _precompute_nuke_intervals(
        self, sorted_events: list[GameEvent]
    ) -> None:
        """Precomputes active nuke intervals during the game.

        Args:
            sorted_events: Chronologically sorted game events list.
        """
        self.nuke_intervals: list[LFNukeInterval] = []
        activations = [
            ev
            for ev in sorted_events
            if ev.event_type == SM5_EVENT_ACTIVATE_NUKE
        ]

        for act in activations:
            nuker_id = act.actor_entity_id
            if not nuker_id:
                continue
            t_start = act.time
            t_end = self.game.duration or 0
            if self.game_ended_at_ms is not None:
                t_end = self.game_ended_at_ms

            for ev in sorted_events:
                if ev.time > t_start and ev.actor_entity_id == nuker_id:
                    if ev.event_type in (
                        SM5_EVENT_DETONATE_NUKE,
                        SM5_EVENT_NUKE_CANCEL,
                    ):
                        t_end = ev.time
                        break

            nuker_name = self.entity_names.get(nuker_id, nuker_id)
            self.nuke_intervals.append(
                LFNukeInterval(
                    start_ms=t_start, end_ms=t_end, nuker_name=nuker_name
                )
            )

    def _process_hud_event_triggers(
        self,
        event: GameEvent,
        replay: LFReplaySystem,
        desc: str,
        resettable_player_ids: set[str] | None = None,
    ) -> None:
        """Processes and logs player-specific and important global HUD events.

        Args:
            event: The parsed GameEvent.
            replay: The active LFReplaySystem.
            desc: The default event description.
            resettable_player_ids: Optional set of player entity IDs that are
                currently in resettable state.
        """
        if len(self.snapshots) < 2:
            return

        prev_players = self.snapshots[-2][1]
        actor_id = event.actor_entity_id
        target_id = event.target_entity_id

        is_target_resettable = False
        if target_id:
            if resettable_player_ids is not None:
                is_target_resettable = target_id in resettable_player_ids
            else:
                player_obj = prev_players.get(target_id) or (
                    replay.game_state.players.get(target_id)
                    if hasattr(replay, 'game_state')
                    and hasattr(replay.game_state, 'players')
                    else None
                )
                if player_obj and callable(
                    getattr(player_obj, 'is_resettable', None)
                ):
                    is_target_resettable = bool(
                        player_obj.is_resettable(event.time) is True
                    )

        actor_name = self.entity_names.get(actor_id or '', actor_id or '')
        target_name = self.entity_names.get(target_id or '', target_id or '')

        if self.entity_id:
            msg = None
            base_msg = None
            target_color_override = None
            et = event.event_type

            if et in (SM5_EVENT_HIT_BASE, SM5_EVENT_DESTROY_BASE):
                msg = self._process_hud_base_event(
                    event=event,
                    et=et,
                    actor_id=actor_id,
                    target_id=target_id,
                    target_name=target_name,
                )

            elif et in (
                SM5_EVENT_DAMAGED_OPPONENT,
                SM5_EVENT_DOWNED_OPPONENT,
                SM5_EVENT_DAMAGED_TEAM,
                SM5_EVENT_DOWNED_TEAM,
            ):
                is_double = False
                if target_id:
                    prev_target = prev_players.get(target_id)
                    was_down_before = bool(
                        prev_target
                        and (
                            prev_target.hp == 0
                            or prev_target.is_down(event.time)
                        )
                    )
                    if target_id in self._down_zap_info:
                        t_down_ms, count = self._down_zap_info[target_id]
                        if 0 <= event.time - t_down_ms <= 1000:
                            count += 1
                            self._down_zap_info[target_id] = (
                                t_down_ms,
                                count,
                            )
                            if count == 2:
                                is_double = True
                        else:
                            del self._down_zap_info[target_id]

                    if not is_double and not was_down_before:
                        is_downed_now = et in (
                            SM5_EVENT_DOWNED_OPPONENT,
                            SM5_EVENT_DOWNED_TEAM,
                        )
                        if not is_downed_now:
                            curr_target = replay.game_state.players.get(
                                target_id
                            )
                            if curr_target and (
                                curr_target.hp == 0
                                or curr_target.is_down(event.time)
                            ):
                                is_downed_now = True
                        if is_downed_now:
                            self._down_zap_info[target_id] = (event.time, 1)

                target_state = None
                if actor_id == self.entity_id:
                    t_state = replay.game_state.players.get(target_id or '')
                    self_state = replay.game_state.players.get(self.entity_id)
                    if t_state and self_state:
                        target_state = t_state
                        if t_state.team_index == self_state.team_index:
                            msg = f'FRIENDLY zap {target_name}'
                        else:
                            msg = f'Zapped {target_name}'
                elif target_id == self.entity_id:
                    a_state = replay.game_state.players.get(actor_id or '')
                    self_state = replay.game_state.players.get(self.entity_id)
                    if a_state and self_state:
                        target_state = self_state
                        if a_state.team_index == self_state.team_index:
                            msg = f'FRIENDLY zap by {actor_name}'
                        else:
                            msg = f'Zapped by {actor_name}'

                if msg and target_state:
                    if is_target_resettable:
                        msg = f'{msg} (Reset)'
                    elif is_double:
                        msg = f'{msg} (Double)'
                    if (
                        actor_id == self.entity_id
                        and target_state.role == LFRole.MEDIC
                    ):
                        msg = f'{msg} (MEDIC HIT)'
                    base_msg = msg
                    show_hp = self.config.get('show_hit_points_in_events', True)
                    bundle = self.config.get('bundle_zap_events', True)
                    is_bundled = False
                    if bundle and self.player_event_log:
                        last_event = self.player_event_log[-1]
                        if (
                            last_event.event_type
                            in (
                                SM5_EVENT_DAMAGED_OPPONENT,
                                SM5_EVENT_DOWNED_OPPONENT,
                                SM5_EVENT_DAMAGED_TEAM,
                                SM5_EVENT_DOWNED_TEAM,
                            )
                            and last_event.actor_id == actor_id
                            and last_event.target_id == target_id
                            and last_event.base_desc == base_msg
                        ):
                            count = last_event.zap_count + 1
                            last_event.zap_count = count

                            multiplied_msg = self._insert_zap_multiplier(
                                last_event.base_desc or base_msg,
                                count,
                            )

                            new_target_color_override = None
                            if show_hp and target_state.max_hp > 1:
                                hp = target_state.hp
                                max_hp = target_state.max_hp
                                boxes = '■' * hp + '□' * (max_hp - hp)
                                updated_full_msg = f'{boxes} {multiplied_msg}'
                                t_team = replay.game_state.teams.get(
                                    target_state.team_index
                                )
                                t_color = (
                                    t_team.color_rgb if t_team else '#ffffff'
                                )
                                new_target_color_override = {boxes: t_color}
                            else:
                                updated_full_msg = multiplied_msg

                            update_entry = LFPlayerEventUpdate(
                                time=event.time,
                                desc=updated_full_msg,
                                target_color_override=new_target_color_override,
                            )
                            last_event.updates.append(update_entry)

                            el_config = self.config.get('elements', {}).get(
                                'player_events', {}
                            )
                            fade_time_s = el_config.get('fade_out_time')
                            if fade_time_s is None:
                                fade_time_s = self.config.get(
                                    'fade_out_time', 3.0
                                )
                            fade_time_ms = int(fade_time_s * 1000)

                            last_event.duration = (
                                event.time - last_event.time
                            ) + fade_time_ms

                            msg = None
                            is_bundled = True

                    if not is_bundled:
                        if show_hp and target_state.max_hp > 1:
                            hp = target_state.hp
                            max_hp = target_state.max_hp
                            boxes = '■' * hp + '□' * (max_hp - hp)
                            msg = f'{boxes} {msg}'
                            t_team = replay.game_state.teams.get(
                                target_state.team_index
                            )
                            t_color = t_team.color_rgb if t_team else '#ffffff'
                            target_color_override = {boxes: t_color}

            elif et == SM5_EVENT_LOCKING:
                if actor_id == self.entity_id:
                    t_state = replay.game_state.players.get(target_id or '')
                    self_state = replay.game_state.players.get(self.entity_id)
                    if t_state and self_state:
                        if t_state.team_index == self_state.team_index:
                            msg = f'FRIENDLY lock {target_name}'
                        else:
                            msg = f'Locking {target_name}'
                    else:
                        msg = f'Locking {target_name}'
                elif target_id == self.entity_id:
                    a_state = replay.game_state.players.get(actor_id or '')
                    self_state = replay.game_state.players.get(self.entity_id)
                    if a_state and self_state:
                        if a_state.team_index == self_state.team_index:
                            msg = f'FRIENDLY lock by {actor_name}'
                        else:
                            msg = f'Locked by {actor_name}'
                    else:
                        msg = f'Locked by {actor_name}'

            elif et in (
                SM5_EVENT_MISSILE_DOWN_OPPONENT,
                SM5_EVENT_MISSILE_DOWN_TEAM,
                SM5_EVENT_MISSILE_DAMAGE_OPPONENT,
                SM5_EVENT_MISSILE_DAMAGE_TEAM,
                SM5_EVENT_MISSILE_MISS,
                SM5_EVENT_MISSILE_BASE_MISS,
                SM5_EVENT_MISSILE_BASE_DAMAGE,
                SM5_EVENT_MISSILE_BASE_DESTROY,
            ):
                found_lock = None
                for ev_entry in reversed(self.player_event_log):
                    if (
                        ev_entry.event_type == SM5_EVENT_LOCKING
                        and ev_entry.actor_id == actor_id
                        and ev_entry.follow_up_time is None
                    ):
                        if target_id is not None:
                            if ev_entry.target_id == target_id:
                                found_lock = ev_entry
                                break
                        else:
                            found_lock = ev_entry
                            break

                follow_up_msg = None
                if et in (
                    SM5_EVENT_MISSILE_DOWN_OPPONENT,
                    SM5_EVENT_MISSILE_DAMAGE_OPPONENT,
                ):
                    if actor_id == self.entity_id:
                        t_state = replay.game_state.players.get(target_id or '')
                        self_state = replay.game_state.players.get(
                            self.entity_id
                        )
                        if t_state and self_state:
                            if t_state.team_index == self_state.team_index:
                                follow_up_msg = (
                                    f'FRIENDLY missile {target_name}'
                                )
                            else:
                                follow_up_msg = f'Missiled {target_name}'
                    elif target_id == self.entity_id:
                        a_state = replay.game_state.players.get(actor_id or '')
                        self_state = replay.game_state.players.get(
                            self.entity_id
                        )
                        if a_state and self_state:
                            if a_state.team_index == self_state.team_index:
                                follow_up_msg = (
                                    f'FRIENDLY missile by {actor_name}'
                                )
                            else:
                                follow_up_msg = f'Missiled by {actor_name}'
                elif et in (
                    SM5_EVENT_MISSILE_DOWN_TEAM,
                    SM5_EVENT_MISSILE_DAMAGE_TEAM,
                ):
                    if actor_id == self.entity_id:
                        follow_up_msg = f'FRIENDLY missile {target_name}'
                    elif target_id == self.entity_id:
                        follow_up_msg = f'FRIENDLY missile by {actor_name}'
                elif et == SM5_EVENT_MISSILE_MISS:
                    if actor_id == self.entity_id:
                        follow_up_msg = 'Missile MISSES'
                    else:
                        if (
                            found_lock
                            and found_lock.target_id == self.entity_id
                        ):
                            a_state = replay.game_state.players.get(
                                actor_id or ''
                            )
                            self_state = replay.game_state.players.get(
                                self.entity_id
                            )
                            if a_state and self_state:
                                if a_state.team_index == self_state.team_index:
                                    follow_up_msg = (
                                        f'FRIENDLY missile from {actor_name} '
                                        'MISSES'
                                    )
                                else:
                                    follow_up_msg = (
                                        f'Missile from {actor_name} MISSES'
                                    )
                elif et in (
                    SM5_EVENT_MISSILE_BASE_MISS,
                    SM5_EVENT_MISSILE_BASE_DAMAGE,
                    SM5_EVENT_MISSILE_BASE_DESTROY,
                ):
                    if actor_id == self.entity_id:
                        if et == SM5_EVENT_MISSILE_BASE_MISS:
                            follow_up_msg = f'Missile misses {target_name}'
                        else:
                            follow_up_msg = f'Missiled base {target_name}'

                if (
                    follow_up_msg
                    and is_target_resettable
                    and et
                    in (
                        SM5_EVENT_MISSILE_DOWN_OPPONENT,
                        SM5_EVENT_MISSILE_DOWN_TEAM,
                        SM5_EVENT_MISSILE_DAMAGE_OPPONENT,
                        SM5_EVENT_MISSILE_DAMAGE_TEAM,
                    )
                ):
                    follow_up_msg = f'{follow_up_msg} (Reset)'

                if found_lock and follow_up_msg:
                    el_config = self.config.get('elements', {}).get(
                        'player_events', {}
                    )
                    fade_time_s = el_config.get('fade_out_time')
                    if fade_time_s is None:
                        fade_time_s = self.config.get('fade_out_time', 3.0)
                    fade_time_ms = int(fade_time_s * 1000)

                    found_lock.follow_up_desc = follow_up_msg
                    found_lock.follow_up_time = event.time
                    found_lock.duration = (
                        event.time - found_lock.time
                    ) + fade_time_ms
                elif follow_up_msg:
                    if et in (
                        SM5_EVENT_MISSILE_DOWN_OPPONENT,
                        SM5_EVENT_MISSILE_DOWN_TEAM,
                        SM5_EVENT_MISSILE_DAMAGE_OPPONENT,
                        SM5_EVENT_MISSILE_DAMAGE_TEAM,
                        SM5_EVENT_MISSILE_BASE_DAMAGE,
                        SM5_EVENT_MISSILE_BASE_DESTROY,
                    ) or (
                        et == SM5_EVENT_MISSILE_MISS
                        and actor_id == self.entity_id
                    ):
                        msg = follow_up_msg

            elif et in (SM5_EVENT_RESUPPLY_AMMO, SM5_EVENT_RESUPPLY_LIVES):
                msg = self._process_hud_resupply_event(
                    event=event,
                    et=et,
                    actor_id=actor_id,
                    target_id=target_id,
                    actor_name=actor_name,
                    target_name=target_name,
                )

            elif et in (SM5_EVENT_AMMO_BOOST, SM5_EVENT_LIFE_BOOST):
                msg = self._process_hud_boost_event(
                    event=event,
                    et=et,
                    actor_id=actor_id,
                    actor_name=actor_name,
                    prev_players=prev_players,
                    replay=replay,
                )

            elif et == SM5_EVENT_PENALTY:
                if actor_id == self.entity_id:
                    msg = 'Received a penalty'

            elif et == SM5_EVENT_ACTIVATE_RAPID_FIRE:
                if actor_id == self.entity_id:
                    msg = 'Activated rapid fire'

            elif et == LASERBALL_EVENT_BLOCK:
                if actor_id == self.entity_id:
                    msg = f'Blocked {target_name}'
                elif target_id == self.entity_id:
                    msg = f'Blocked by {actor_name}'

            elif et == LASERBALL_EVENT_STEAL:
                if actor_id == self.entity_id:
                    msg = f'Stole ball from {target_name}'
                elif target_id == self.entity_id:
                    msg = f'Ball stolen by {actor_name}'

            elif et == LASERBALL_EVENT_PASS:
                if actor_id == self.entity_id:
                    msg = f'Passed ball to {target_name}'
                elif target_id == self.entity_id:
                    msg = f'Ball passed by {actor_name}'

            elif et == LASERBALL_EVENT_GOAL:
                if actor_id == self.entity_id:
                    msg = 'SCORED A GOAL'

            elif et == LASERBALL_EVENT_CLEAR:
                if actor_id == self.entity_id:
                    msg = f'Cleared ball to {target_name}'
                elif target_id == self.entity_id:
                    msg = f'Cleared ball by {actor_name}'

            if msg:
                log_entry = LFPlayerEventLogEntry(
                    time=event.time,
                    desc=msg,
                    actor_id=actor_id,
                    target_id=target_id,
                    event_type=et,
                    target_color_override=target_color_override,
                )
                if et in (
                    SM5_EVENT_DAMAGED_OPPONENT,
                    SM5_EVENT_DOWNED_OPPONENT,
                    SM5_EVENT_DAMAGED_TEAM,
                    SM5_EVENT_DOWNED_TEAM,
                ):
                    log_entry.base_desc = base_msg
                    log_entry.zap_count = 1
                elif et in (SM5_EVENT_HIT_BASE, SM5_EVENT_DESTROY_BASE):
                    log_entry.base_desc = msg
                    log_entry.zap_count = 1
                self.player_event_log.append(log_entry)

        if not self.game.is_laserball:
            for pid, player in replay.game_state.players.items():
                prev_player = prev_players.get(pid)
                if not prev_player:
                    continue

                if prev_player.lives > 0 and player.lives == 0:
                    p_name = self.entity_names.get(pid, pid)
                    role_prefix = (
                        f'{player.role.display_name} '
                        if player.role is not None
                        else ''
                    )
                    elim_segments: list[tuple[str, str | None]] = []
                    if role_prefix:
                        elim_segments.append((role_prefix, None))
                    elim_segments.append((p_name, p_name))
                    elim_segments.append((' eliminated', None))
                    self.event_log.append(
                        LFEventLogEntry(
                            time=event.time,
                            desc=f'{role_prefix}{p_name} eliminated',
                            is_important=True,
                            actor_id=None,
                            target_id=pid,
                            segments=elim_segments,
                        )
                    )

                elif (
                    player.role == LFRole.MEDIC
                    and player.lives < prev_player.lives
                    and player.lives > 0
                    and any(
                        val % 5 == 0
                        for val in range(player.lives, prev_player.lives)
                    )
                ):
                    p_name = self.entity_names.get(pid, pid)
                    lives_suffix = f' has {player.lives} lives left'
                    desc = f'Medic {p_name}{lives_suffix}'
                    self.event_log.append(
                        LFEventLogEntry(
                            time=event.time,
                            desc=desc,
                            is_important=True,
                            actor_id=None,
                            target_id=pid,
                            segments=[
                                ('Medic ', None),
                                (p_name, p_name),
                                (lives_suffix, None),
                            ],
                        )
                    )

                elif (
                    player.role == LFRole.COMMANDER
                    and not player.is_eliminated()
                    and player.special_points > prev_player.special_points
                    and any(
                        val % SM5_SPECIAL_POINTS_NUKE == 0
                        for val in range(
                            prev_player.special_points + 1,
                            player.special_points + 1,
                        )
                    )
                ):
                    p_name = self.entity_names.get(pid, pid)
                    nukes = player.special_points // SM5_SPECIAL_POINTS_NUKE
                    nuke_suffix = (
                        ' has a nuke' if nukes == 1 else f' has {nukes} nukes'
                    )
                    desc = f'{p_name}{nuke_suffix}'
                    self.event_log.append(
                        LFEventLogEntry(
                            time=event.time,
                            desc=desc,
                            is_important=True,
                            actor_id=pid,
                            target_id=None,
                            segments=[(p_name, p_name), (nuke_suffix, None)],
                        )
                    )

    def _insert_zap_multiplier(self, text: str, count: int) -> str:
        """Inserts a zap multiplier (e.g. x2, x3) after 'zap' or 'Zapped'."""
        multiplier = f' x{count}'
        if re.search(r'(?i)zapped', text):
            return re.sub(
                r'(?i)zapped',
                lambda m: f'{m.group(0)}{multiplier}',
                text,
                count=1,
            )
        elif re.search(r'(?i)zap', text):
            return re.sub(
                r'(?i)zap',
                lambda m: f'{m.group(0)}{multiplier}',
                text,
                count=1,
            )
        return text

    def _get_state_at(
        self, time_ms: int
    ) -> tuple[dict[str, LFReplayPlayerState], dict[int, LFReplayTeamState]]:
        """Retrieves and interpolates player/team states at time_ms.

        Args:
            time_ms: The millisecond timestamp.

        Returns:
            tuple: Cloned player and team states at the timestamp.
        """
        times = (
            self._snapshot_times
            if self._snapshot_times
            else [snap[0] for snap in self.snapshots]
        )
        idx = bisect.bisect_right(times, time_ms)
        if idx == 0:
            _, players, teams = self.snapshots[0]
        else:
            _, players, teams = self.snapshots[idx - 1]

        cloned_players = {
            pid: self._copy_player_state(p) for pid, p in players.items()
        }
        cloned_teams = {
            tid: self._copy_team_state(t) for tid, t in teams.items()
        }

        for player in cloned_players.values():
            player.update_downtime(time_ms)
            if player.has_authoritative_lives:
                player.update_lives(time_ms)
            if player.has_authoritative_ammo:
                player.update_shots(time_ms)
            if player.has_authoritative_missiles:
                player.update_missiles(time_ms)

        return cloned_players, cloned_teams

    def _resolve_element_style(
        self, el_config: dict[str, object]
    ) -> UIElementStyle:
        """Resolves styling properties from configuration.

        Args:
            el_config: Dictionary containing element configuration.

        Returns:
            UIElementStyle: The resolved style.
        """
        style_config = el_config.get('style', {})
        global_style = {
            'font': self.config.get('font', 'GoogleSans-Bold'),
            'style': self.config.get('style', 'normal'),
            'size': self.config.get('size', 20),
            'color': self.config.get('color', '#ffffffff'),
            'background_color': self.config.get(
                'background_color', '#00000000'
            ),
        }

        font = style_config.get('font', global_style['font'])
        style_type = style_config.get('style', global_style['style'])
        size = style_config.get(
            'size', el_config.get('size', global_style['size'])
        )
        color = style_config.get('color', global_style['color'])
        bg_color = style_config.get(
            'background_color', global_style['background_color']
        )

        return UIElementStyle(
            font=font,
            style=style_type,
            size=size,
            color=color,
            background_color=bg_color,
        )

    def _translate_position_compat(
        self, x: float | None, y: float | None
    ) -> str:
        """Translates coordinate pairs to legacy position strings for compat.

        Args:
            x: Relative X coordinate.
            y: Relative Y coordinate.

        Returns:
            str: The legacy position description string.
        """
        if x == 0.1 and y == 0.9:
            return 'bottom left'
        if x == 0.9 and y == 0.5:
            return 'top right'
        if x == 0.5 and (y == 0.05 or y == 0.09):
            return 'top center'
        if x == 0.9 and y == 0.05:
            return 'top right'
        if x in (0.2, 0.4, 0.6, 0.8) and y == 0.13:
            return 'top left'
        return ''

    def _parse_indicator_interval(self, val: int | str | None) -> int | None:
        """Parses a visual indicator interval from configuration value.

        Args:
            val: The configuration value (int or str).

        Returns:
            int | None: The parsed interval integer, or None if invalid/none.
        """
        if val is None:
            return None
        if isinstance(val, int):
            return val if val > 0 else None
        if isinstance(val, str):
            val_clean = val.strip().lower()
            if val_clean in ('none', 'null', ''):
                return None
            match = re.search(r'\d+', val_clean)
            if match:
                parsed = int(match.group())
                return parsed if parsed > 0 else None
        return None

    def _find_recent_base_zap_event(
        self,
        target_id: str | None,
        event_time_ms: int,
    ) -> LFPlayerEventLogEntry | None:
        """Finds a recent un-destroyed base event for the current player.

        Searches backward through the player event log for an event targeting
        the specified base within the allowed zap bundling window.

        Args:
            target_id: The entity ID of the target base, or None.
            event_time_ms: Timestamp in milliseconds of the new event.

        Returns:
            LFPlayerEventLogEntry | None: The matching event entry if found
                within the bundling window and not yet destroyed, else None.
        """
        for ev in reversed(self.player_event_log):
            if (
                ev.actor_id == self.entity_id
                and ev.target_id == target_id
                and ev.event_type
                in (
                    SM5_EVENT_HIT_BASE,
                    SM5_EVENT_DESTROY_BASE,
                )
            ):
                if ev.desc.startswith('Destroyed base') or any(
                    u.desc.startswith('Destroyed base') for u in ev.updates
                ):
                    break
                last_time_ms = ev.updates[-1].time if ev.updates else ev.time
                if event_time_ms - last_time_ms <= BASE_ZAP_BUNDLE_WINDOW_MS:
                    return ev
                break
        return None

    def _bundle_hud_base_event(
        self,
        event: GameEvent,
        ev: LFPlayerEventLogEntry,
        et: str,
        target_name: str,
    ) -> None:
        """Bundles a base interaction update into an existing log entry.

        Updates the zap count, appends the replacement text update, and
        extends the total duration of the base event entry.

        Args:
            event: The game event triggering the update.
            ev: The existing player event log entry being updated.
            et: The event type string code (e.g. '0203', '0204').
            target_name: The display name of the target base entity.
        """
        count = ev.zap_count + 1
        ev.zap_count = count
        if et == SM5_EVENT_DESTROY_BASE:
            new_desc = f'Destroyed base {target_name}'
        else:
            new_desc = f'{count}x Zapped base {target_name}'

        ev.updates.append(
            LFPlayerEventUpdate(
                time=event.time,
                desc=new_desc,
            )
        )
        el_config = self.config.get('elements', {}).get('player_events', {})
        fade_time_s = el_config.get('fade_out_time')
        if fade_time_s is None:
            fade_time_s = self.config.get('fade_out_time', 3.0)
        fade_time_ms = int(fade_time_s * MS_PER_SECOND)
        ev.duration = (event.time - ev.time) + fade_time_ms

    def _process_hud_base_event(
        self,
        event: GameEvent,
        et: str,
        actor_id: str | None,
        target_id: str | None,
        target_name: str,
    ) -> str | None:
        """Processes a base interaction event and returns the HUD message.

        Checks whether the focused player interacted with a base (zapping or
        destroying without a missile) and returns the corresponding player
        message string to display, or bundles consecutive zaps within 8 seconds
        into updates on the existing log entry.

        Args:
            event: The game event triggering the base interaction.
            et: The event type string code (e.g. '0203', '0204').
            actor_id: The entity ID of the actor player, or None.
            target_id: The entity ID of the target base, or None.
            target_name: The display name of the target base entity.

        Returns:
            str | None: The event message description, or None if no message
                should be shown or if the event was bundled.
        """
        if actor_id != self.entity_id:
            return None

        bundle = self.config.get('bundle_zap_events', True)
        if bundle:
            prev_ev = self._find_recent_base_zap_event(
                target_id=target_id,
                event_time_ms=event.time,
            )
            if prev_ev is not None:
                self._bundle_hud_base_event(
                    event=event,
                    ev=prev_ev,
                    et=et,
                    target_name=target_name,
                )
                return None

        if et == SM5_EVENT_HIT_BASE:
            return f'Zapped base {target_name}'
        if et == SM5_EVENT_DESTROY_BASE:
            return f'Destroyed base {target_name}'
        return None

    def _process_hud_resupply_event(
        self,
        event: GameEvent,
        et: str,
        actor_id: str | None,
        target_id: str | None,
        actor_name: str,
        target_name: str,
    ) -> str | None:
        """Processes a resupply event and returns the message description.

        Analyzes individual resupply events (0500 and 0502) to determine if the
        current player is receiving a resupply, giving one to a teammate, or
        if another resupply player completed a double resupply on a target.

        Args:
            event: The parsed GameEvent.
            et: The event type string (e.g. '0500', '0502').
            actor_id: The entity ID of the actor player, or None.
            target_id: The entity ID of the target player, or None.
            actor_name: The codename of the actor player.
            target_name: The codename of the target player.

        Returns:
            str | None: The event message description, or None if no message
                should be added.
        """
        if target_id == self.entity_id:
            return self._process_hud_received_resupply_event(
                event=event,
                et=et,
                actor_name=actor_name,
            )
        if actor_id == self.entity_id and target_id:
            return self._process_hud_given_resupply_event(
                event=event,
                et=et,
                target_id=target_id,
                target_name=target_name,
            )
        if actor_id != self.entity_id and target_id:
            self._process_hud_other_resupply_event(
                event=event,
                et=et,
                target_id=target_id,
                target_name=target_name,
            )
        return None

    def _process_hud_received_resupply_event(
        self,
        event: GameEvent,
        et: str,
        actor_name: str,
    ) -> str | None:
        """Processes a resupply event received by the focus player.

        Updates received resupply trackers and detects double resupplies when
        both ammo and medic resupply the focus player within 1000ms.

        Args:
            event: The parsed GameEvent.
            et: The event type string (e.g. '0500', '0502').
            actor_name: The codename of the actor player.

        Returns:
            str | None: The event message description, or None if an existing
                event was updated in-place.
        """
        if et == SM5_EVENT_RESUPPLY_AMMO:
            self._last_ammo_resup = LFResupplyTracker(
                time_ms=event.time, actor_name=actor_name
            )
            if (
                self._last_medic_resup
                and event.time - self._last_medic_resup.time_ms <= 1000
            ):
                msg = (
                    f'Double-resupply by {actor_name} and '
                    f'{self._last_medic_resup.actor_name}'
                )
                if self._update_double_resupply_event(
                    prev_time=self._last_medic_resup.time_ms,
                    event_time=event.time,
                    double_resup_msg=msg,
                    target_id=self.entity_id,
                ):
                    return None
                return msg
            return f'Resupplied shots by {actor_name}'

        self._last_medic_resup = LFResupplyTracker(
            time_ms=event.time, actor_name=actor_name
        )
        if (
            self._last_ammo_resup
            and event.time - self._last_ammo_resup.time_ms <= 1000
        ):
            msg = (
                f'Double-resupply by '
                f'{self._last_ammo_resup.actor_name} '
                f'and {actor_name}'
            )
            if self._update_double_resupply_event(
                prev_time=self._last_ammo_resup.time_ms,
                event_time=event.time,
                double_resup_msg=msg,
                target_id=self.entity_id,
            ):
                return None
            return msg
        return f'Resupplied lives by {actor_name}'

    def _process_hud_given_resupply_event(
        self,
        event: GameEvent,
        et: str,
        target_id: str,
        target_name: str,
    ) -> str:
        """Processes a resupply event given by the focus player.

        Checks if the other resupply player already resupplied the same target
        within the last 1000ms, prepending 'DOUBLE ' if so.

        Args:
            event: The parsed GameEvent.
            et: The event type string (e.g. '0500', '0502').
            target_id: The entity ID of the target player.
            target_name: The codename of the target player.

        Returns:
            str: The event message description.
        """
        if et == SM5_EVENT_RESUPPLY_AMMO:
            self._last_ammo_resup_by_me[target_id] = event.time
            prev_other = self._last_medic_resup_by_other.get(target_id)
            if prev_other is not None and event.time - prev_other <= 1000:
                return f'DOUBLE resupplied shots for {target_name}'
            return f'Resupplied shots for {target_name}'

        self._last_medic_resup_by_me[target_id] = event.time
        prev_other = self._last_ammo_resup_by_other.get(target_id)
        if prev_other is not None and event.time - prev_other <= 1000:
            return f'DOUBLE resupplied lives for {target_name}'
        return f'Resupplied lives for {target_name}'

    def _process_hud_other_resupply_event(
        self,
        event: GameEvent,
        et: str,
        target_id: str,
        target_name: str,
    ) -> None:
        """Processes a resupply event given by another player.

        Records the resupply timestamp for the target and updates a recent
        focus-player resupply event on the same target if within 1000ms.

        Args:
            event: The parsed GameEvent.
            et: The event type string (e.g. '0500', '0502').
            target_id: The entity ID of the target player.
            target_name: The codename of the target player.
        """
        if et == SM5_EVENT_RESUPPLY_AMMO:
            self._last_ammo_resup_by_other[target_id] = event.time
            prev_me = self._last_medic_resup_by_me.get(target_id)
            if prev_me is not None and event.time - prev_me <= 1000:
                self._update_double_resupply_event(
                    prev_time=prev_me,
                    event_time=event.time,
                    double_resup_msg=(
                        f'DOUBLE resupplied lives for {target_name}'
                    ),
                    target_id=target_id,
                )
            return

        self._last_medic_resup_by_other[target_id] = event.time
        prev_me = self._last_ammo_resup_by_me.get(target_id)
        if prev_me is not None and event.time - prev_me <= 1000:
            self._update_double_resupply_event(
                prev_time=prev_me,
                event_time=event.time,
                double_resup_msg=f'DOUBLE resupplied shots for {target_name}',
                target_id=target_id,
            )

    def _process_hud_boost_event(
        self,
        event: GameEvent,
        et: str,
        actor_id: str | None,
        actor_name: str,
        prev_players: dict[str, LFReplayPlayerState],
        replay: LFReplaySystem,
    ) -> str | None:
        """Processes a team boost event and returns the message description.

        Analyzes team boost events (0510 and 0512) to check if the current
        player is the one performing the boost or is on the receiving team.

        Args:
            event: The parsed GameEvent.
            et: The event type string (e.g. '0510', '0512').
            actor_id: The entity ID of the actor player, or None.
            actor_name: The codename of the actor player.
            prev_players: The dict of player states from the previous tick.
            replay: The active replay simulation system.

        Returns:
            str | None: The event message description, or None if no message
                should be added.
        """
        msg: str | None = None
        if actor_id == self.entity_id:
            if et == SM5_EVENT_AMMO_BOOST:
                msg = 'Ammo-boosted team'
            else:
                msg = 'Life-boosted team'
        elif actor_id != self.entity_id:
            a_state = replay.game_state.players.get(actor_id or '')
            self_state = replay.game_state.players.get(self.entity_id)
            prev_self = prev_players.get(self.entity_id)
            if (
                a_state
                and self_state
                and prev_self
                and a_state.team_index == self_state.team_index
            ):
                if (
                    prev_self.can_receive_resupply(event.time)
                    and prev_self.lives > 0
                ):
                    if et == SM5_EVENT_AMMO_BOOST:
                        msg = f'Shot-boosted by {actor_name}'
                    else:
                        msg = f'Life-boosted by {actor_name}'
        return msg

    def _update_double_resupply_event(
        self,
        prev_time: int,
        event_time: int,
        double_resup_msg: str,
        target_id: str | None = None,
    ) -> bool:
        """Finds and updates a previous single resupply with a double resupply.

        Searches the player event log in reverse to find a matching resupply
        event that occurred at prev_time. If found, updates it to a double
        resupply description and adjusts its duration.

        Args:
            prev_time: The timestamp of the previous resupply event.
            event_time: The timestamp of the current double resupply event.
            double_resup_msg: The double resupply description string.
            target_id: The optional entity ID of the target player to match.

        Returns:
            bool: True if the previous event was found and updated, else False.
        """
        el_config: dict[str, object] = self.config.get('elements', {}).get(
            'player_events', {}
        )
        fade_time_s: float | None = el_config.get('fade_out_time')
        if fade_time_s is None:
            fade_time_s = self.config.get('fade_out_time', 3.0)
        fade_time_ms: int = int(fade_time_s * 1000)

        for ev in reversed(self.player_event_log):
            if (
                ev.time == prev_time
                and ev.desc.startswith('Resupplied ')
                and (target_id is None or ev.target_id == target_id)
            ):
                ev.double_resup_desc = double_resup_msg
                ev.double_resup_time = event_time
                ev.duration = (event_time - prev_time) + fade_time_ms
                return True
        return False

    def _build_variables_blob(
        self,
        game_time_ms: int,
        players: dict[str, LFReplayPlayerState],
        teams: dict[int, LFReplayTeamState] | None = None,
    ) -> dict[str, str]:
        """Builds a dictionary of text variables for Jinja rendering.

        Args:
            game_time_ms: The current game time in milliseconds.
            players: The dictionary of player states.
            teams: Optional dictionary of team states.

        Returns:
            dict[str, str]: A dictionary mapping variable names to their values.
        """
        variables = {
            'game_type': f'Game Type: {self.game.game_type}',
            'normalized_game_type': self.game.normalized_game_type or '',
        }

        # Date of the game
        el_config_date = self.config.get('elements', {}).get('date_of_game', {})
        format_str = el_config_date.get('format')
        date_text = ''
        if self.game.timestamp:
            if format_str:
                try:
                    date_text = self.game.timestamp.strftime(format_str)
                except Exception:
                    date_text = self.game.timestamp.strftime('%Y-%m-%d')
            else:
                month_str = str(self.game.timestamp.month)
                day_str = str(self.game.timestamp.day)
                year_str = self.game.timestamp.strftime('%y')
                date_text = f'{month_str}/{day_str}/{year_str}'
        elif self.game.start:
            date_text = self.game.start
        variables['date_of_game'] = date_text

        # User defined texts
        for i in range(1, 13):
            key = f'user_defined_text_{i}'
            el_config_user = self.config.get('elements', {}).get(key, {})
            user_text = el_config_user.get('text', '')
            variables[key] = user_text

        # Centre/Arena name
        variables['centre_name'] = (
            self.game.arena_name or self.game.centre or ''
        )

        # Time variable
        variables['time'] = self._format_game_time(game_time_ms=game_time_ms)

        # Player-specific variables
        if self.entity_id and self.entity_id in players:
            p_state = players[self.entity_id]
            variables['player_name'] = self.player_name or ''
            variables['player_role'] = (
                p_state.role.display_name if p_state.role else ''
            )
            variables['player_score'] = str(p_state.score)
        else:
            variables['player_name'] = ''
            variables['player_role'] = ''
            variables['player_score'] = ''

        diff_text, _ = self._compute_team_score_diff(teams=teams)
        variables['team_score_diff'] = diff_text

        # Laserball variables
        if self.game.is_laserball:
            if teams:
                sorted_teams = sorted(
                    teams.values(), key=lambda t: t.team_index
                )
                variables['team_scores'] = ' : '.join(
                    str(t.score) for t in sorted_teams
                )
            else:
                variables['team_scores'] = ''

            carrier_name = ''
            carrier_team_name = ''
            carrier_team_color = ''
            for p in players.values():
                if p.has_ball:
                    carrier_name = self.entity_names.get(
                        p.entity_id, p.entity_id
                    )
                    if teams and p.team_index in teams:
                        carrier_team_name = teams[p.team_index].name or ''
                        carrier_team_color = teams[p.team_index].color_rgb or ''
                    break
            variables['ball_carrier'] = carrier_name
            variables['ball_carrier_team'] = carrier_team_name
            variables['ball_carrier_team_color'] = carrier_team_color

            if (
                self.entity_id
                and self.entity_id in players
                and players[self.entity_id].has_ball
            ):
                variables['ball_indicator'] = '[img:ball.png]'
                variables['ball_indicator_2'] = '[img:ball.png]'
                variables['has_ball'] = 'True'
            else:
                variables['ball_indicator'] = ''
                variables['ball_indicator_2'] = ''
                variables['has_ball'] = 'False'
        else:
            variables['team_scores'] = ''
            variables['ball_carrier'] = ''
            variables['ball_carrier_team'] = ''
            variables['ball_carrier_team_color'] = ''
            variables['ball_indicator'] = ''
            variables['ball_indicator_2'] = ''
            variables['has_ball'] = 'False'

        return variables

    def _render_jinja_text(
        self,
        template_str: str,
        local_vars: dict[str, str],
    ) -> str:
        """Renders a Jinja template string using the local variables cache.

        Args:
            template_str: The Jinja template string to render.
            local_vars: The variables dictionary.

        Returns:
            str: The rendered text string.
        """
        cache_key = (template_str, frozenset(local_vars.items()))
        if cache_key in self._jinja_cache:
            return self._jinja_cache[cache_key]

        try:
            template = self._jinja_env.from_string(template_str)
            rendered = template.render(local_vars)
        except Exception as e:
            # Fall back to template_str if rendering fails
            print(f'Warning: Jinja rendering failed: {e}')
            rendered = template_str

        self._jinja_cache[cache_key] = rendered
        return rendered

    def _create_ui_element(
        self, element_key: str, text: str | None = None, **kwargs: object
    ) -> UIElement | None:
        """Resolves configuration and styling to construct a UIElement.

        Args:
            element_key: Key of the element in the configuration.
            text: The optional text string of the element.
            kwargs: Extra attributes for initialization.

        Returns:
            UIElement | None: The element if enabled, otherwise None.
        """
        el_config = self.config.get('elements', {}).get(element_key, {})
        if not el_config.get('enabled', True):
            return None

        style = self._resolve_element_style(el_config)
        x = el_config.get('x')
        y = el_config.get('y')
        align = el_config.get('align')
        extents = el_config.get('extents')
        icon = el_config.get('icon')

        pos_compat = self._translate_position_compat(x, y)

        kwargs_copy = dict(kwargs)
        elem_type = kwargs_copy.pop('element_type', 'text')

        if 'extents' not in kwargs_copy and extents is not None:
            kwargs_copy['extents'] = extents
        if 'icon' not in kwargs_copy and icon is not None:
            kwargs_copy['icon'] = icon

        kwarg_indicator = kwargs_copy.pop('indicator_interval', None)

        config_indicator = (
            el_config.get('indicator_interval')
            or el_config.get('indicator')
            or el_config.get('interval')
            or el_config.get('indicators')
        )
        if config_indicator is not None:
            indicator_interval = self._parse_indicator_interval(
                config_indicator
            )
        else:
            indicator_interval = kwarg_indicator

        text_val = text if text is not None else el_config.get('text')

        formatted_text = None
        if elem_type == 'text':
            formatted_text = el_config.get('formatted_text')
            if formatted_text is None or formatted_text == '':
                formatted_text = f'{{{{ {element_key} }}}}'

            local_vars = dict(self.current_variables)
            raw_val = text_val if text_val is not None else ''
            local_vars[element_key] = raw_val

            text_val = self._render_jinja_text(
                template_str=formatted_text,
                local_vars=local_vars,
            )

        text_segments = kwargs_copy.pop('text_segments', None)
        if text_segments is not None:
            raw_val = text if text is not None else el_config.get('text', '')
            if raw_val and text_val and raw_val != text_val:
                if raw_val in text_val:
                    idx = text_val.find(raw_val)
                    prefix = text_val[:idx]
                    suffix = text_val[idx + len(raw_val) :]
                    adjusted_segments: list[tuple[str, str | None]] = []
                    if prefix:
                        adjusted_segments.append((prefix, None))
                    adjusted_segments.extend(text_segments)
                    if suffix:
                        adjusted_segments.append((suffix, None))
                    text_segments = adjusted_segments
                else:
                    text_segments = [(text_val, None)]
            kwargs_copy['text_segments'] = text_segments

        pregame_delay = self.config.get(
            'pregame_delay_ms', DEFAULT_PREGAME_DELAY_MS
        )
        actual_duration_ms = self.get_actual_duration_ms()
        video_end_ms = self.get_video_end_ms()

        offset_setting = kwargs_copy.pop(
            'start_time_offset',
            el_config.get('start_time_offset', 'beginning of video'),
        )
        offset = 0
        if offset_setting == 'beginning of game':
            offset = pregame_delay
        elif offset_setting == 'end of game':
            offset = pregame_delay + actual_duration_ms

        end_offset_setting = kwargs_copy.pop(
            'end_time_offset',
            el_config.get('end_time_offset', 'beginning of game'),
        )
        end_offset = 0
        if end_offset_setting == 'beginning of game':
            end_offset = pregame_delay
        elif end_offset_setting == 'end of game':
            end_offset = pregame_delay + actual_duration_ms

        raw_start = kwargs_copy.pop(
            'visible_start_ms',
            el_config.get('visible_start_ms', 0),
        )
        visible_start = raw_start + offset

        raw_end = kwargs_copy.pop(
            'visible_end_ms',
            el_config.get('visible_end_ms', 0),
        )
        if raw_end == 0 and end_offset_setting == 'beginning of game':
            visible_end = video_end_ms
        else:
            visible_end = raw_end + end_offset
        fade_in = kwargs_copy.pop(
            'fade_in_ms',
            el_config.get('fade_in_ms', 0),
        )
        fade_out = kwargs_copy.pop(
            'fade_out_ms',
            el_config.get('fade_out_ms', 0),
        )

        return UIElement(
            element_type=elem_type,
            position=pos_compat,
            text=text_val,
            style=style,
            x=x,
            y=y,
            align=align,
            indicator_interval=indicator_interval,
            visible_start_ms=visible_start,
            visible_end_ms=visible_end,
            fade_in_ms=fade_in,
            fade_out_ms=fade_out,
            formatted_text=formatted_text,
            **kwargs_copy,
        )

    def _compile_player_scoreboard_data(
        self,
        team_players: list[LFReplayPlayerState],
        time_ms: int,
    ) -> tuple[list[LFScoreboardPlayerData], LFScoreboardTeamTotals]:
        """Compiles players stats and calculates team totals.

        Args:
            team_players: List of team players.
            time_ms: Current millisecond timestamp.

        Returns:
            tuple[list[LFScoreboardPlayerData], LFScoreboardTeamTotals]:
                The compiled player data objects and the totals object.
        """
        players_data = []
        tot_score = 0
        tot_lives = 0
        tot_shots = 0
        tot_missiles = 0
        tot_spec = 0
        tot_hp = 0
        tot_goals = 0
        tot_assists = 0
        tot_steals = 0
        tot_clears = 0
        tot_blocks = 0
        tot_shots_fired = 0
        tot_shots_landed = 0
        tot_missiles_fired = 0
        tot_missiles_landed = 0
        tot_nukes_detonated = 0
        tot_nukes_activated = 0
        tot_nuke_cancels = 0
        tot_own_nuke_cancels = 0
        tot_medic_hits = 0
        tot_own_medic_hits = 0
        tot_medic_nukes = 0
        tot_times_zapped = 0
        tot_times_zapped_opp = 0

        stats_by_id = {}
        actual_dur = self.game.duration or self.game_ended_at_ms or 0
        if time_ms >= actual_dur and actual_dur > 0 and self.game.sm5_stats:
            stats_by_id = {s.entity_id: s for s in self.game.sm5_stats}

        for p in team_players:
            codename = self.entity_names.get(p.entity_id, p.entity_id)
            s = stats_by_id.get(p.entity_id)
            p_shots_f = s.shots_fired if s and s.shots_fired else p.shots_fired
            p_shots_l = s.shots_hit if s and s.shots_hit else p.shots_hit
            p_msl_f = p.missiles_fired
            p_msl_l = s.missile_hits if s and s.missile_hits else p.missiles_hit
            p_nk_det = (
                s.nukes_detonated
                if s and s.nukes_detonated
                else p.nukes_detonated
            )
            p_nk_act = (
                s.nukes_activated
                if s and s.nukes_activated
                else p.nukes_activated
            )
            p_nk_canc = (
                s.nuke_cancels if s and s.nuke_cancels else p.nuke_cancels
            )
            p_own_nk_canc = (
                s.own_nuke_cancels
                if s and s.own_nuke_cancels
                else p.own_nuke_cancels
            )
            p_med_h = s.medic_hits if s and s.medic_hits else p.medic_hits
            p_own_med_h = (
                s.own_medic_hits if s and s.own_medic_hits else p.own_medic_hits
            )
            p_med_nk = s.medic_nukes if s and s.medic_nukes else p.medic_nukes
            p_zapped = (
                s.times_zapped if s and s.times_zapped else p.times_zapped
            )
            p_zapped_opp = (
                s.shot_opponent
                if s and s.shot_opponent
                else p.times_zapped_opponents
            )

            players_data.append(
                LFScoreboardPlayerData(
                    codename=codename,
                    role_name=p.role.display_name if p.role else '',
                    score=p.score,
                    lives=p.lives,
                    shots=p.shots,
                    missiles=p.missiles,
                    special_points=p.special_points,
                    hp=p.hp,
                    max_hp=p.max_hp,
                    is_down=p.is_down(time_ms),
                    is_eliminated=p.is_eliminated(),
                    penalties=p.penalties,
                    goals=p.goals,
                    assists=p.assists,
                    steals=p.steals,
                    clears=p.clears,
                    blocks=p.blocks,
                    has_ball=p.has_ball,
                    shots_fired=p_shots_f,
                    shots_landed=p_shots_l,
                    missiles_fired=p_msl_f,
                    missiles_landed=p_msl_l,
                    nukes_detonated=p_nk_det,
                    nukes_activated=p_nk_act,
                    nuke_cancels=p_nk_canc,
                    own_nuke_cancels=p_own_nk_canc,
                    medic_hits=p_med_h,
                    own_medic_hits=p_own_med_h,
                    medic_nukes=p_med_nk,
                    times_zapped=p_zapped,
                    times_zapped_opponents=p_zapped_opp,
                )
            )
            tot_score += p.score
            tot_lives += p.lives
            tot_shots += p.shots
            tot_missiles += p.missiles
            tot_spec += p.special_points
            tot_goals += p.goals
            tot_assists += p.assists
            tot_steals += p.steals
            tot_clears += p.clears
            tot_blocks += p.blocks
            tot_shots_fired += p_shots_f
            tot_shots_landed += p_shots_l
            tot_missiles_fired += p_msl_f
            tot_missiles_landed += p_msl_l
            tot_nukes_detonated += p_nk_det
            tot_nukes_activated += p_nk_act
            tot_nuke_cancels += p_nk_canc
            tot_own_nuke_cancels += p_own_nk_canc
            tot_medic_hits += p_med_h
            tot_own_medic_hits += p_own_med_h
            tot_medic_nukes += p_med_nk
            tot_times_zapped += p_zapped
            tot_times_zapped_opp += p_zapped_opp
            if p.max_hp > 1:
                tot_hp += p.hp

        totals = LFScoreboardTeamTotals(
            score=tot_score,
            lives=tot_lives,
            shots=tot_shots,
            missiles=tot_missiles,
            special_points=tot_spec,
            hp=tot_hp,
            goals=tot_goals,
            assists=tot_assists,
            steals=tot_steals,
            clears=tot_clears,
            blocks=tot_blocks,
            shots_fired=tot_shots_fired,
            shots_landed=tot_shots_landed,
            missiles_fired=tot_missiles_fired,
            missiles_landed=tot_missiles_landed,
            nukes_detonated=tot_nukes_detonated,
            nukes_activated=tot_nukes_activated,
            nuke_cancels=tot_nuke_cancels,
            own_nuke_cancels=tot_own_nuke_cancels,
            medic_hits=tot_medic_hits,
            own_medic_hits=tot_own_medic_hits,
            medic_nukes=tot_medic_nukes,
            times_zapped=tot_times_zapped,
            times_zapped_opponents=tot_times_zapped_opp,
        )
        return players_data, totals

    def _build_team_scoreboard_data(
        self,
        team: LFReplayTeamState,
        players: dict[str, LFReplayPlayerState],
        time_ms: int,
    ) -> LFScoreboardTeamData:
        """Builds scoreboard stats data for a single team.

        Args:
            team: The team state object.
            players: Dictionary containing player states.
            time_ms: Current millisecond timestamp.

        Returns:
            LFScoreboardTeamData: Compiled team scoreboard data object.
        """
        anim = self.config.get('animation', 'ease-in-out')
        trans_list = self.team_transitions.get(team.team_index, [])
        vr = get_visual_rank(
            team.team_index, time_ms, trans_list, team.ranking, anim
        )

        team_players = [
            p for p in players.values() if p.team_index == team.team_index
        ]
        if self.game.is_laserball:
            team_players.sort(key=lambda p: p.ranking_score, reverse=True)
        else:
            team_players.sort(key=lambda p: p.score, reverse=True)

        players_data, totals = self._compile_player_scoreboard_data(
            team_players, time_ms
        )

        return LFScoreboardTeamData(
            team_index=team.team_index,
            team_name=team.name,
            team_score=team.score,
            color_rgb=team.color_rgb,
            players=players_data,
            visual_rank=vr,
            totals=totals,
        )

    def _create_scoreboard_element(
        self,
        teams: dict[int, LFReplayTeamState],
        players: dict[str, LFReplayPlayerState],
        time_ms: int,
    ) -> UIElement | None:
        """Constructs the scoreboard element containing animated ranks.

        Args:
            teams: Map of team index to team state.
            players: Map of player ID to player state.
            time_ms: The current millisecond timestamp.

        Returns:
            UIElement | None: The scoreboard element if enabled.
        """
        el_config = self.config.get('elements', {}).get('scoreboard', {})
        if not el_config.get('enabled', True):
            return None

        teams_data = [
            self._build_team_scoreboard_data(
                team=t, players=players, time_ms=time_ms
            )
            for t in teams.values()
        ]

        return self._create_ui_element(
            'scoreboard',
            element_type='scoreboard',
            scoreboard_data=LFScoreboardData(teams=teams_data),
        )

    def _format_game_time(self, game_time_ms: int) -> str:
        """Formats the game timer string according to the configured mode.

        In ``remaining`` mode (default), counts down from the scheduled game
        duration to ``00:00`` (stopping early if the game ended prior to the
        scheduled duration). During the last second, switches from ``MM:SS`` to
        ``SS:ss`` where ``ss`` is 1/100th of a second. In ``elapsed`` mode,
        counts up from ``00:00``.

        Args:
            game_time_ms: Current game time in milliseconds.

        Returns:
            str: Formatted timer string.
        """
        time_cfg = self.config.get('elements', {}).get('time', {})
        mode = TimerMode.from_str(time_cfg.get('mode'))

        actual_end_ms = self.game.duration
        if self.game_ended_at_ms is not None:
            actual_end_ms = self.game_ended_at_ms

        elapsed_ms = max(0, game_time_ms)
        if actual_end_ms is not None and elapsed_ms > actual_end_ms:
            elapsed_ms = actual_end_ms

        if mode == TimerMode.REMAINING:
            scheduled_ms = self.game.duration or 0
            display_ms = max(0, scheduled_ms - elapsed_ms)
            if 0 < display_ms < MS_PER_SECOND:
                centiseconds = display_ms // MS_PER_CENTISECOND
                return f'00:{centiseconds:02d}'
        else:
            display_ms = elapsed_ms

        total_seconds = display_ms // MS_PER_SECOND
        minutes = total_seconds // SECONDS_PER_MINUTE
        seconds = total_seconds % SECONDS_PER_MINUTE
        return f'{minutes:02d}:{seconds:02d}'

    def _add_global_hud_elements(
        self,
        elements: list[UIElement],
        teams: dict[int, LFReplayTeamState],
        players: dict[str, LFReplayPlayerState],
        time_ms: int,
    ) -> None:
        """Adds global HUD elements like game type, time, and scoreboard.

        Args:
            elements: List of visual elements to append to.
            teams: Current team states.
            players: Current player states.
            time_ms: Current millisecond timestamp.
        """
        el_game_type = self._create_ui_element(
            'game_type',
            text=f'Game Type: {self.game.game_type}',
            element_type='text',
        )
        if el_game_type:
            elements.append(el_game_type)

        el_norm_game_type = self._create_ui_element(
            'normalized_game_type',
            text=self.game.normalized_game_type or '',
            element_type='text',
        )
        if el_norm_game_type:
            elements.append(el_norm_game_type)

        time_text = self._format_game_time(game_time_ms=time_ms)

        el_time = self._create_ui_element(
            'time', text=time_text, element_type='text'
        )
        if el_time:
            elements.append(el_time)

        el_sb = self._create_scoreboard_element(
            teams=teams, players=players, time_ms=time_ms
        )
        if el_sb:
            elements.append(el_sb)

        el_config_date = self.config.get('elements', {}).get('date_of_game', {})
        format_str = el_config_date.get('format')
        date_text = ''
        if self.game.timestamp:
            if format_str:
                try:
                    date_text = self.game.timestamp.strftime(format_str)
                except Exception:
                    date_text = self.game.timestamp.strftime('%Y-%m-%d')
            else:
                month_str = str(self.game.timestamp.month)
                day_str = str(self.game.timestamp.day)
                year_str = self.game.timestamp.strftime('%y')
                date_text = f'{month_str}/{day_str}/{year_str}'
        elif self.game.start:
            date_text = self.game.start

        if date_text:
            el_date = self._create_ui_element(
                'date_of_game',
                text=date_text,
                element_type='text',
            )
            if el_date:
                elements.append(el_date)

        for i in range(1, 13):
            el_user = self._create_ui_element(
                f'user_defined_text_{i}',
                element_type='text',
            )
            if el_user:
                elements.append(el_user)

        centre_text = self.game.arena_name or self.game.centre or ''
        el_centre = self._create_ui_element(
            'centre_name',
            text=centre_text,
            element_type='text',
        )
        if el_centre:
            elements.append(el_centre)

        diff_text, ahead_color = self._compute_team_score_diff(teams=teams)
        diff_segments: list[tuple[str, str | None]] | None = (
            [(diff_text, ahead_color)] if diff_text else None
        )
        el_diff = self._create_ui_element(
            'team_score_diff',
            text=diff_text,
            element_type='text',
            text_segments=diff_segments,
        )
        if el_diff:
            elements.append(el_diff)

        el_momentum = self._create_team_score_momentum_element(
            teams=teams, time_ms=time_ms
        )
        if el_momentum:
            elements.append(el_momentum)

        self._add_laserball_global_hud_elements(
            elements=elements, teams=teams, players=players
        )

    def _compute_momentum_history(self) -> None:
        """Computes team score difference history and max absolute diff."""
        history: list[LFMomentumPoint] = []
        for snap_time_ms, _, teams in self.snapshots:
            if len(teams) < 2:
                continue
            sorted_teams = sorted(teams.values(), key=lambda t: t.team_index)
            team_1, team_2 = sorted_teams[0], sorted_teams[1]
            diff = team_1.score - team_2.score
            t_ms = max(0, int(snap_time_ms))

            if not history and t_ms > 0:
                history.append(LFMomentumPoint(time_ms=0, score_diff=0))

            if history and history[-1].time_ms == t_ms:
                history[-1].score_diff = diff
            else:
                history.append(LFMomentumPoint(time_ms=t_ms, score_diff=diff))

        max_abs_diff = 0
        for pt in history:
            abs_diff = abs(pt.score_diff)
            if abs_diff > max_abs_diff:
                max_abs_diff = abs_diff

        self.momentum_history = history
        self.momentum_max_abs_diff = max_abs_diff

    def _get_momentum_total_game_ms(self) -> int:
        """Returns the scheduled or effective total game length in ms.

        Returns:
            int: Total game length in milliseconds (at least 1).
        """
        if self.game.duration is not None and self.game.duration > 0:
            return int(self.game.duration)
        if self.game_ended_at_ms is not None and self.game_ended_at_ms > 0:
            return int(self.game_ended_at_ms)
        if self._snapshot_times and self._snapshot_times[-1] > 0:
            return int(self._snapshot_times[-1])
        return 1

    def _create_team_score_momentum_element(
        self,
        teams: dict[int, LFReplayTeamState],
        time_ms: int,
    ) -> UIElement | None:
        """Creates the team score momentum element when enabled.

        Args:
            teams: Current team states mapping.
            time_ms: Current game time in milliseconds.

        Returns:
            UIElement | None: The momentum element, or None if disabled or
                fewer than two teams exist.
        """
        if len(teams) < 2:
            return None

        el_config = self.config.get('elements', {}).get(
            'team_score_momentum', {}
        )
        if not el_config.get('enabled', True):
            return None

        sorted_teams = sorted(teams.values(), key=lambda t: t.team_index)
        team_1, team_2 = sorted_teams[0], sorted_teams[1]
        team1_color = team_1.color_rgb or MOMENTUM_DEFAULT_TEAM1_COLOR_HEX
        team2_color = team_2.color_rgb or MOMENTUM_DEFAULT_TEAM2_COLOR_HEX

        raw_scale = (
            str(
                el_config.get(
                    'scale',
                    el_config.get('momentum_scale', MOMENTUM_SCALE_LINEAR),
                )
            )
            .strip()
            .lower()
        )
        scale = (
            MOMENTUM_SCALE_LOGARITHMIC
            if raw_scale == MOMENTUM_SCALE_LOGARITHMIC
            else MOMENTUM_SCALE_LINEAR
        )

        raw_opacity = el_config.get('opacity', 1.0)
        try:
            opacity = max(0.0, min(1.0, float(raw_opacity)))
        except (TypeError, ValueError):
            opacity = 1.0

        total_game_ms = self._get_momentum_total_game_ms()
        elapsed_ms = max(0, min(total_game_ms, int(time_ms)))

        momentum_data = LFMomentumData(
            history=self.momentum_history,
            max_abs_diff=self.momentum_max_abs_diff,
            elapsed_ms=elapsed_ms,
            total_game_ms=total_game_ms,
            team1_color_rgb=team1_color,
            team2_color_rgb=team2_color,
            scale=scale,
        )
        return self._create_ui_element(
            'team_score_momentum',
            element_type='team_score_momentum',
            alpha=opacity,
            momentum_data=momentum_data,
        )

    def _compute_team_score_diff(
        self, teams: dict[int, LFReplayTeamState] | None
    ) -> tuple[str, str | None]:
        """Computes the absolute score difference and leading team color.

        Returns an empty string and None for Laserball games, fewer than two
        teams, or tied scores.

        Args:
            teams: Current team states mapping, or None.

        Returns:
            tuple[str, str | None]: Formatted absolute difference string and
                the leading team's RGB hex color (or None).
        """
        if self.game.is_laserball or not teams or len(teams) < 2:
            return ('', None)
        sorted_teams = sorted(teams.values(), key=lambda t: t.team_index)
        team_a, team_b = sorted_teams[0], sorted_teams[1]
        diff = abs(team_a.score - team_b.score)
        if diff == 0:
            return ('', None)
        ahead_team = team_a if team_a.score > team_b.score else team_b
        return (str(diff), ahead_team.color_rgb)

    def _add_laserball_global_hud_elements(
        self,
        elements: list[UIElement],
        teams: dict[int, LFReplayTeamState],
        players: dict[str, LFReplayPlayerState],
    ) -> None:
        """Adds Laserball-specific global HUD elements for scores and carrier.

        Args:
            elements: List of visual elements to append to.
            teams: Current team states mapping.
            players: Current player states mapping.
        """
        if not self.game.is_laserball:
            return

        if teams:
            sorted_teams = sorted(teams.values(), key=lambda t: t.team_index)
            score_text = ' : '.join(str(t.score) for t in sorted_teams)
            lb_segments: list[tuple[str, str | None]] = []
            for idx, team in enumerate(sorted_teams):
                if idx > 0:
                    lb_segments.append((' : ', None))
                lb_segments.append((str(team.score), team.color_rgb))

            el_team_scores = self._create_ui_element(
                'team_scores',
                text=score_text,
                element_type='text',
                text_segments=lb_segments,
            )
            if el_team_scores:
                elements.append(el_team_scores)

        for p in players.values():
            if p.has_ball:
                carrier_name = self.entity_names.get(p.entity_id, p.entity_id)
                carrier_team = teams.get(p.team_index) if teams else None
                carrier_color = carrier_team.color_rgb if carrier_team else None
                carrier_segments: list[tuple[str, str | None]] = [
                    ('[img:ball.png] ', None),
                    (carrier_name, carrier_color),
                ]
                el_carrier = self._create_ui_element(
                    'ball_carrier',
                    text=f'[img:ball.png] {carrier_name}',
                    element_type='text',
                    text_segments=carrier_segments,
                )
                if el_carrier:
                    elements.append(el_carrier)
                break

    def _add_player_stats_hud_elements(
        self,
        elements: list[UIElement],
        p_state: LFReplayPlayerState,
        teams: dict[int, LFReplayTeamState] | None = None,
        players: dict[str, LFReplayPlayerState] | None = None,
        time_ms: int = 0,
    ) -> None:
        """Adds text stats and Counter HUD elements for the focused player.

        Args:
            elements: List of visual elements to append to.
            p_state: Player state of the focused player.
            teams: Optional mapping of team index to team state.
            players: Optional mapping of entity ID to player state.
            time_ms: Current game timestamp in milliseconds.
        """
        stats_defs = [
            ('player_name', f'{self.player_name}'),
        ]
        if p_state.role:
            stats_defs.append(('player_role', f'{p_state.role.display_name}'))
        if not self.game.is_laserball:
            stats_defs.append(('player_score', f'{p_state.score}'))

        player_events_in_color = self.config.get('player_events_in_color', True)
        t_state = teams.get(p_state.team_index) if teams else None
        team_color = t_state.color_rgb if t_state else None
        if not team_color and self.game.teams:
            for t in self.game.teams:
                if t.team_index == p_state.team_index:
                    team_color = t.color_rgb
                    break

        player_to_color: dict[str, str] = {}
        if teams and players:
            for pid, player in players.items():
                name = self.entity_names.get(pid, pid)
                ts = teams.get(player.team_index)
                color = ts.color_rgb if ts else '#ffffff'
                player_to_color[name] = color
        if team_color and self.player_name:
            player_to_color[self.player_name] = team_color

        color_map = player_to_color if player_events_in_color else None

        for key, text in stats_defs:
            kwargs: dict[str, object] = {}
            if key == 'player_name' and color_map:
                kwargs['player_to_color'] = color_map
            el = self._create_ui_element(
                key, text=text, element_type='text', **kwargs
            )
            if el:
                elements.append(el)

        if p_state.role is not None:
            el_lives = self._create_ui_element(
                'player_lives',
                element_type='counter',
                current_value=p_state.lives,
                max_value=p_state.role.max_lives,
            )
            if el_lives:
                elements.append(el_lives)

            if p_state.role.max_shots > 0:
                el_shots = self._create_ui_element(
                    'player_shots',
                    element_type='counter',
                    current_value=p_state.shots,
                    max_value=p_state.role.max_shots,
                )
                if el_shots:
                    elements.append(el_shots)

            if p_state.role.start_missiles > 0:
                el_missiles = self._create_ui_element(
                    'player_missiles',
                    element_type='counter',
                    current_value=p_state.missiles,
                    max_value=p_state.role.start_missiles,
                    indicator_interval=1,
                )
                if el_missiles:
                    elements.append(el_missiles)

            if p_state.max_hp > 1:
                el_hp = self._create_ui_element(
                    'player_hitpoints',
                    element_type='counter',
                    current_value=p_state.hp,
                    max_value=p_state.max_hp,
                    indicator_interval=1,
                )
                if el_hp:
                    if p_state.is_down(time_ms):
                        el_hp.brightness = 0.5
                    elements.append(el_hp)

            if p_state.role != LFRole.HEAVY:
                if p_state.role == LFRole.COMMANDER:
                    sp_interval = 20
                elif p_state.role in (LFRole.SCOUT, LFRole.AMMO):
                    sp_interval = 15
                elif p_state.role == LFRole.MEDIC:
                    sp_interval = 10
                else:
                    sp_interval = None

                el_pspec = self._create_ui_element(
                    'player_special_points',
                    element_type='counter',
                    current_value=p_state.special_points,
                    max_value=99,
                    indicator_interval=sp_interval,
                )
                if el_pspec:
                    elements.append(el_pspec)

    def _add_player_downtime_hud_element(
        self,
        elements: list[UIElement],
        p_state: LFReplayPlayerState,
        time_ms: int,
    ) -> None:
        """Adds a downtime bar HUD element if the player is currently down.

        Args:
            elements: List of visual elements to append to.
            p_state: Player state of the focused player.
            time_ms: Current millisecond timestamp.
        """
        if p_state.is_down(time_ms):
            safe_rem_ms = max(0, p_state.resettable_starts_at_ms - time_ms)
            res_base_ms = max(time_ms, p_state.resettable_starts_at_ms)
            resettable_rem_ms = max(
                0, p_state.downtime_ends_at_ms - res_base_ms
            )

            el_dt = self._create_ui_element(
                'downtime',
                element_type='downtime_bar',
                safe_ms=safe_rem_ms,
                resettable_ms=resettable_rem_ms,
                total_downtime_ms=self.downtime_params.total_downtime_ms,
            )
            if el_dt:
                elements.append(el_dt)

    def _get_ball_indicator_speed(self) -> float:
        """Returns the configured speed multiplier for ball indicators.

        Checks the ball indicator element configs, style blocks, and top-level
        config for a speed setting, falling back to the default speed.

        Returns:
            The positive speed multiplier (default: 3.0).
        """
        elements_cfg = self.config.get('elements', {})
        b1_cfg = elements_cfg.get('ball_indicator', {})
        b2_cfg = elements_cfg.get('ball_indicator_2', {})

        speed_val = self.config.get('ball_indicator_speed')
        if speed_val is None:
            if isinstance(b1_cfg, dict) and 'speed' in b1_cfg:
                b1_speed = b1_cfg.get('speed')
                if b1_speed != DEFAULT_BALL_INDICATOR_SPEED:
                    speed_val = b1_speed
            if (
                speed_val is None
                and isinstance(b2_cfg, dict)
                and 'speed' in b2_cfg
            ):
                b2_speed = b2_cfg.get('speed')
                if b2_speed != DEFAULT_BALL_INDICATOR_SPEED:
                    speed_val = b2_speed
            if speed_val is None and isinstance(b1_cfg, dict):
                b1_style = b1_cfg.get('style')
                if isinstance(b1_style, dict):
                    speed_val = b1_style.get('speed')
            if speed_val is None and isinstance(b2_cfg, dict):
                b2_style = b2_cfg.get('style')
                if isinstance(b2_style, dict):
                    speed_val = b2_style.get('speed')
            if speed_val is None:
                speed_val = self.config.get('speed')
            if speed_val is None and isinstance(b1_cfg, dict):
                speed_val = b1_cfg.get('speed')
            if speed_val is None and isinstance(b2_cfg, dict):
                speed_val = b2_cfg.get('speed')

        if speed_val is not None:
            try:
                parsed_speed = float(speed_val)
                if parsed_speed > 0:
                    return parsed_speed
            except (ValueError, TypeError):
                pass
        return DEFAULT_BALL_INDICATOR_SPEED

    def _add_player_ball_hud_element(
        self,
        elements: list[UIElement],
        p_state: LFReplayPlayerState,
        time_ms: int,
    ) -> None:
        """Adds fading ball indicator HUD elements if player holds the ball.

        Fades opacity between ball_indicator and ball_indicator_2 based on the
        configured speed multiplier so that there is always an indicator
        visible and their combined opacity is 1.0.

        Args:
            elements: List of visual elements to append to.
            p_state: Player state of the focused player.
            time_ms: Current millisecond timestamp into the game.
        """
        if not self.game.is_laserball or not p_state.has_ball:
            return

        speed = self._get_ball_indicator_speed()
        cycle_float = (time_ms * speed) / 1000.0
        cycle_idx = math.floor(cycle_float)
        is_even = cycle_idx % 2 == 0

        progress = cycle_float - cycle_idx
        if is_even:
            alpha_left = 1.0 - progress
        else:
            alpha_left = progress
        alpha_left = max(0.0, min(1.0, alpha_left))
        alpha_right = round(1.0 - alpha_left, 10)

        el_left = self._create_ui_element(
            'ball_indicator',
            text='[img:ball.png]',
            element_type='text',
            alpha=alpha_left,
        )
        if el_left:
            elements.append(el_left)

        el_right = self._create_ui_element(
            'ball_indicator_2',
            text='[img:ball.png]',
            element_type='text',
            alpha=alpha_right,
        )
        if el_right:
            elements.append(el_right)

    def player_has_ball_at(self, time_ms: int) -> bool:
        """Determines whether the focused player possesses the ball.

        Checks the precomputed replay state snapshots at the specified game
        time to determine if the player is holding the ball.

        Args:
            time_ms: Current millisecond timestamp into the game.

        Returns:
            bool: True if the focused player is holding the ball at time_ms.
        """
        if not self.entity_id or not self.snapshots:
            return False
        times = (
            self._snapshot_times
            if self._snapshot_times
            else [snap[0] for snap in self.snapshots]
        )
        idx = bisect.bisect_right(times, time_ms)
        if idx == 0:
            _, players, _ = self.snapshots[0]
        else:
            _, players, _ = self.snapshots[idx - 1]
        p_state = players.get(self.entity_id)
        return bool(p_state and p_state.has_ball)

    def _add_player_hud_elements(
        self,
        elements: list[UIElement],
        players: dict[str, LFReplayPlayerState],
        time_ms: int,
        teams: dict[int, LFReplayTeamState] | None = None,
    ) -> None:
        """Adds player-specific HUD elements if a target player is focused.

        Args:
            elements: List of visual elements to append to.
            players: Current player states.
            time_ms: Current millisecond timestamp.
            teams: Optional current team states.
        """
        if not self.entity_id or self.entity_id not in players:
            return

        p_state = players[self.entity_id]
        self._add_player_stats_hud_elements(
            elements=elements,
            p_state=p_state,
            teams=teams,
            players=players,
            time_ms=time_ms,
        )
        self._add_player_downtime_hud_element(elements, p_state, time_ms)
        self._add_player_ball_hud_element(elements, p_state, time_ms)

    def _get_active_multiline_lines(
        self,
        event_list: list[LFPlayerEventLogEntry] | list[LFEventLogEntry],
        time_ms: int,
        fade_time_ms: int,
        max_lines: int = 3,
        is_game_events: bool = False,
    ) -> list[LFMultilineSlot | None]:
        """Simulates event timeline to allocate events to lines/slots.

        Tracks slots and expires events dynamically as time advances.

        Args:
            event_list: A list of logged event objects containing 'time' and
                'desc'.
            time_ms: The target timestamp in milliseconds.
            fade_time_ms: The default display duration in milliseconds.
            max_lines: Maximum number of slots to display.
            is_game_events: True to enable dynamic nuke durations.

        Returns:
            list[LFMultilineSlot | None]: List of slots with active events.
        """
        sorted_events = sorted(event_list, key=lambda e: e.time)
        slots: list[LFMultilineSlot | None] = [None] * max_lines

        for ev in sorted_events:
            ev_time = ev.time
            if ev_time > time_ms:
                break

            for i in range(max_lines):
                slot = slots[i]
                if slot is not None and slot.end <= ev_time:
                    slots[i] = None

            is_nuke_act = False
            duration = fade_time_ms
            if (
                isinstance(ev, LFPlayerEventLogEntry)
                and ev.duration is not None
            ):
                duration = ev.duration

            if (
                is_game_events
                and isinstance(ev, LFEventLogEntry)
                and ev.is_important
            ):
                if 'activates nuke' in ev.desc:
                    is_nuke_act = True
                    t_end = time_ms
                    for interval in self.nuke_intervals:
                        if interval.start_ms == ev_time:
                            t_end = interval.end_ms
                            break
                    duration = t_end - ev_time

            if duration <= 0:
                continue

            slot_idx = -1
            for i in range(max_lines):
                if slots[i] is None:
                    slot_idx = i
                    break

            if slot_idx == -1 and not is_game_events and max_lines > 0:
                slot_idx = min(
                    range(max_lines),
                    key=lambda idx: (
                        slots[idx].start if slots[idx] is not None else 0
                    ),
                )

            if slot_idx != -1:
                text: str = ev.desc
                target_color_override = None
                if isinstance(ev, LFPlayerEventLogEntry):
                    target_color_override = ev.target_color_override
                    if (
                        ev.double_resup_desc is not None
                        and ev.double_resup_time is not None
                        and time_ms >= ev.double_resup_time
                    ):
                        text = ev.double_resup_desc
                    elif (
                        ev.follow_up_desc is not None
                        and ev.follow_up_time is not None
                        and time_ms >= ev.follow_up_time
                    ):
                        text = ev.follow_up_desc
                    else:
                        for update in ev.updates:
                            if time_ms >= update.time:
                                text = update.desc
                                if update.target_color_override is not None:
                                    target_color_override = (
                                        update.target_color_override
                                    )

                segments = (
                    ev.segments if isinstance(ev, LFEventLogEntry) else None
                )
                slots[slot_idx] = LFMultilineSlot(
                    text=text,
                    start=ev_time,
                    end=ev_time + duration,
                    is_nuke_act=is_nuke_act,
                    duration=duration,
                    target_color_override=target_color_override,
                    segments=segments,
                )

        for i in range(max_lines):
            slot = slots[i]
            if slot is not None and slot.end <= time_ms:
                slots[i] = None

        return slots

    def _add_player_event_hud_element(
        self,
        elements: list[UIElement],
        time_ms: int,
        anim: str,
        player_to_color: dict[str, str] | None = None,
    ) -> None:
        """Adds recent player-specific event HUD elements if active.

        Args:
            elements: List of visual elements to append to.
            time_ms: Current millisecond timestamp.
            anim: Animation function name.
            player_to_color: Optional player names to hex colors dictionary.
        """
        if not self.entity_id:
            return

        el_config = self.config.get('elements', {}).get('player_events', {})
        if not el_config.get('enabled', True):
            return

        fade_time_s = el_config.get('fade_out_time')
        if fade_time_s is None:
            fade_time_s = self.config.get('fade_out_time', 3.0)
        fade_time_ms = int(fade_time_s * MS_PER_SECOND)

        fade_duration_s = el_config.get('fade_duration')
        if fade_duration_s is None:
            fade_duration_s = self.config.get(
                'fade_duration', DEFAULT_FADE_DURATION_S
            )
        fade_duration_ms = int(fade_duration_s * MS_PER_SECOND)

        max_lines = el_config.get('max_lines', 4)
        slots = self._get_active_multiline_lines(
            event_list=self.player_event_log,
            time_ms=time_ms,
            fade_time_ms=fade_time_ms,
            max_lines=max_lines,
            is_game_events=False,
        )

        base_y = el_config.get('y', 0.2)
        font_size = el_config.get('style', {}).get('size', 18)
        line_height = (font_size * 1.3) / 800

        for line_idx, slot in enumerate(slots):
            if slot is not None:
                elapsed = time_ms - slot.start
                alpha = get_fade_alpha(
                    elapsed, slot.duration, anim, fade_duration_ms
                )
                y_offset = base_y + line_idx * line_height
                line_color_map = (
                    dict(player_to_color) if player_to_color else {}
                )
                overrides = slot.target_color_override
                if overrides:
                    line_color_map.update(overrides)
                el = self._create_ui_element(
                    'player_events',
                    text=slot.text,
                    element_type='text',
                    alpha=alpha,
                    player_to_color=line_color_map,
                )
                if el:
                    el.y = y_offset
                    elements.append(el)

    def _add_game_event_hud_element(
        self,
        elements: list[UIElement],
        time_ms: int,
        anim: str,
        player_to_color: dict[str, str] | None = None,
    ) -> None:
        """Adds recent important game event HUD elements if active.

        Args:
            elements: List of visual elements to append to.
            time_ms: Current millisecond timestamp.
            anim: Animation function name.
            player_to_color: Optional player names to hex colors dictionary.
        """
        el_config = self.config.get('elements', {}).get('game_events', {})
        if not el_config.get('enabled', True):
            return

        fade_time_s = el_config.get('fade_out_time')
        if fade_time_s is None:
            fade_time_s = self.config.get('fade_out_time', 5.0)
        fade_time_ms = int(fade_time_s * MS_PER_SECOND)

        fade_duration_s = el_config.get('fade_duration')
        if fade_duration_s is None:
            fade_duration_s = self.config.get(
                'fade_duration', DEFAULT_FADE_DURATION_S
            )
        fade_duration_ms = int(fade_duration_s * MS_PER_SECOND)

        max_lines = el_config.get('max_lines', 3)
        important_events = [ev for ev in self.event_log if ev.is_important]

        slots = self._get_active_multiline_lines(
            event_list=important_events,
            time_ms=time_ms,
            fade_time_ms=fade_time_ms,
            max_lines=max_lines,
            is_game_events=True,
        )

        base_y = el_config.get('y', 0.25)
        font_size = el_config.get('style', {}).get('size', 20)
        line_height = (font_size * 1.3) / 800

        for line_idx, slot in enumerate(slots):
            if slot is not None:
                if slot.is_nuke_act:
                    alpha = 1.0
                else:
                    elapsed = time_ms - slot.start
                    alpha = get_fade_alpha(
                        elapsed, slot.duration, anim, fade_duration_ms
                    )

                y_offset = base_y + line_idx * line_height
                text_segments = None
                line_color_map = player_to_color
                if slot.segments is not None and player_to_color is not None:
                    text_segments = resolve_event_segments(
                        slot.segments, player_to_color
                    )
                    line_color_map = None
                el = self._create_ui_element(
                    'game_events',
                    text=slot.text,
                    element_type='text',
                    alpha=alpha,
                    player_to_color=line_color_map,
                    text_segments=text_segments,
                )
                if el:
                    el.y = y_offset
                    elements.append(el)

    def _add_event_hud_elements(
        self,
        elements: list[UIElement],
        players: dict[str, LFReplayPlayerState],
        teams: dict[int, LFReplayTeamState],
        time_ms: int,
    ) -> None:
        """Adds all event elements to HUD.

        Includes scroller, player events, and game events.

        Args:
            elements: List of visual elements to append to.
            players: Dictionary of player states.
            teams: Dictionary of team states.
            time_ms: Current millisecond timestamp.
        """
        anim = self.config.get('animation', 'ease-in-out')

        player_to_color: dict[str, str] = {}
        for pid, player in players.items():
            name = self.entity_names.get(pid, pid)
            t_state = teams.get(player.team_index)
            color = t_state.color_rgb if t_state else '#ffffff'
            player_to_color[name] = color

        player_events_in_color = self.config.get('player_events_in_color', True)
        color_map = player_to_color if player_events_in_color else None

        self._add_player_event_hud_element(
            elements=elements,
            time_ms=time_ms,
            anim=anim,
            player_to_color=color_map,
        )
        self._add_game_event_hud_element(
            elements=elements,
            time_ms=time_ms,
            anim=anim,
            player_to_color=color_map,
        )

        el_scroller = self._create_ui_element(
            'all_game_events',
            element_type='event_scroller',
            events_data=list(self.event_log),
            player_to_color=player_to_color,
        )
        if el_scroller:
            elements.append(el_scroller)

    def get_actual_duration_ms(self) -> int:
        """Returns the actual duration of the game in milliseconds.

        Returns:
            int: Game duration in milliseconds.
        """
        if self.game_ended_at_ms is not None:
            return self.game_ended_at_ms
        return self.game.duration or 0

    def get_video_end_ms(self) -> int:
        """Calculates the end timestamp of the video in milliseconds.

        Returns:
            int: The calculated end timestamp in milliseconds.
        """
        pregame_delay = self.config.get(
            'pregame_delay_ms', DEFAULT_PREGAME_DELAY_MS
        )
        video_end_ms = self.config.get('video_end_ms')
        if video_end_ms is not None:
            return int(video_end_ms)
        extra_footage_ms = self.config.get(
            'extra_footage_ms', DEFAULT_EXTRA_FOOTAGE_MS
        )
        return int(
            self.get_actual_duration_ms() + extra_footage_ms + pregame_delay
        )

    def generate_at(self, time_ms: int) -> list[UIElement]:
        """Generates HUD elements at a specific millisecond timestamp.

        Calculates the active user interface elements for the current game
        state, including global, player-specific, and event-log elements.

        Args:
            time_ms: The millisecond timestamp.

        Returns:
            list[UIElement]: The list of active UI HUD elements.
        """
        self.current_time_ms = time_ms
        orig_config = self.config

        # Get pregame delay and game duration to resolve animated properties
        pregame_delay_ms = orig_config.get(
            'pregame_delay_ms', DEFAULT_PREGAME_DELAY_MS
        )
        if (
            isinstance(pregame_delay_ms, dict)
            and 'keyframes' in pregame_delay_ms
        ):
            pregame_delay_ms = resolve_animated_value(
                pregame_delay_ms,
                time_ms,
                pregame_delay_ms=DEFAULT_PREGAME_DELAY_MS,
                game_duration_ms=self.game.duration or 0,
            )

        actual_duration_ms = self.game.duration
        if self.game_ended_at_ms is not None:
            actual_duration_ms = self.game_ended_at_ms
        if actual_duration_ms is None:
            actual_duration_ms = 0

        self.config = resolve_config_dict(
            orig_config,
            time_ms,
            pregame_delay_ms=pregame_delay_ms,
            game_duration_ms=actual_duration_ms,
        )

        try:
            game_time_ms = max(0, time_ms - pregame_delay_ms)

            if (
                self.game_ended_at_ms is not None
                and game_time_ms > self.game_ended_at_ms
            ):
                game_time_ms = self.game_ended_at_ms

            players, teams = self._get_state_at(game_time_ms)
            self.current_variables = self._build_variables_blob(
                game_time_ms=game_time_ms,
                players=players,
                teams=teams,
            )
            elements: list[UIElement] = []

            self._add_global_hud_elements(
                elements=elements,
                teams=teams,
                players=players,
                time_ms=game_time_ms,
            )
            self._add_player_hud_elements(
                elements=elements,
                players=players,
                time_ms=game_time_ms,
                teams=teams,
            )
            self._add_event_hud_elements(
                elements=elements,
                players=players,
                teams=teams,
                time_ms=game_time_ms,
            )

            # Apply camera shake
            total_strength = 0.0
            for shake in self.camera_shakes:
                start = shake.start_ms
                duration = shake.duration_ms
                if start <= game_time_ms < start + duration:
                    elapsed = game_time_ms - start
                    factor = 1.0 - (elapsed / duration)
                    total_strength += shake.strength * factor

            if total_strength > 0.0:
                dx = random.uniform(-total_strength, total_strength)
                dy = random.uniform(-total_strength, total_strength)
                for el in elements:
                    if el.x is not None:
                        el.x += dx
                    if el.y is not None:
                        el.y += dy

            # Update alpha of each element based on visibility and fading
            video_end_ms = self.get_video_end_ms()
            for el in elements:
                if el.visible_end_ms >= video_end_ms:
                    is_past_end = False
                else:
                    is_past_end = time_ms >= el.visible_end_ms

                if time_ms < el.visible_start_ms or is_past_end:
                    el.alpha = 0.0
                else:
                    multiplier = 1.0
                    if (
                        el.fade_in_ms > 0
                        and time_ms < el.visible_start_ms + el.fade_in_ms
                    ):
                        multiplier = (
                            time_ms - el.visible_start_ms
                        ) / el.fade_in_ms
                    elif (
                        el.fade_out_ms > 0
                        and time_ms >= el.visible_end_ms - el.fade_out_ms
                    ):
                        multiplier = (
                            el.visible_end_ms - time_ms
                        ) / el.fade_out_ms
                    el.alpha *= max(0.0, min(1.0, multiplier))

            return elements
        finally:
            self.config = orig_config

    def _detect_camera_shakes(self) -> None:
        """Precomputes camera shakes from the game's event history."""
        if not self.entity_id:
            return

        player_entity = next(
            (e for e in self.game.entities if e.entity_id == self.entity_id),
            None,
        )
        if not player_entity:
            return

        player_team_idx = player_entity.team_index

        for event in self.game.events:
            # 1. Player is missiled (0.01 strength, 500 ms duration)
            if (
                event.event_type
                in (
                    SM5_EVENT_MISSILE_DOWN_OPPONENT,
                    SM5_EVENT_MISSILE_DOWN_TEAM,
                )
                and event.target_entity_id == self.entity_id
            ):
                self.camera_shakes.append(
                    LFCameraShake(
                        start_ms=event.time,
                        duration_ms=500,
                        strength=0.01,
                    )
                )
                self.missile_flashes_ms.append(event.time)

            # 2. Enemy commander detonates nuke (0.03 strength, 1s duration)
            elif event.event_type == SM5_EVENT_DETONATE_NUKE:
                actor_id = event.actor_entity_id
                actor_entity = next(
                    (e for e in self.game.entities if e.entity_id == actor_id),
                    None,
                )
                if (
                    actor_entity
                    and actor_entity.type == 'player'
                    and actor_entity.team_index != player_team_idx
                    and actor_entity.category == LFRole.COMMANDER.role_id
                ):
                    self.camera_shakes.append(
                        LFCameraShake(
                            start_ms=event.time,
                            duration_ms=MS_PER_SECOND,
                            strength=0.03,
                        )
                    )
                    self.nuke_flashes.append(event.time)

    def _detect_hit_borders(self) -> None:
        """Precomputes hit border instances for the current player."""
        if not self.entity_id:
            return

        player_entity = next(
            (e for e in self.game.entities if e.entity_id == self.entity_id),
            None,
        )
        if not player_entity:
            return

        player_team_idx = player_entity.team_index

        hb_config = self.config.get('elements', {}).get('hit_border', {})
        enabled = hb_config.get('enabled', True)
        if not enabled:
            return

        dur_hp_s = hb_config.get('duration_hp_s', 0.5)
        dur_down_s = hb_config.get('duration_down_s', 1.0)
        max_scale = hb_config.get('max_scale', 1.2)
        color_zapped_hp = hb_config.get('color_zapped_hp', '#ffff00')
        color_resupplied = hb_config.get('color_resupplied', '#ffffff')
        color_other = hb_config.get('color_other', '#ff0000')
        color_penalty = hb_config.get('color_penalty', '#ffff00')

        for event in self.game.events:
            event_type = event.event_type
            is_zap = event_type in (
                SM5_EVENT_DAMAGED_OPPONENT,
                SM5_EVENT_DOWNED_OPPONENT,
                SM5_EVENT_DAMAGED_TEAM,
                SM5_EVENT_DOWNED_TEAM,
            )
            is_missile = event_type in (
                SM5_EVENT_MISSILE_DOWN_OPPONENT,
                SM5_EVENT_MISSILE_DOWN_TEAM,
            )
            is_resupply = event_type in (
                SM5_EVENT_RESUPPLY_AMMO,
                SM5_EVENT_RESUPPLY_LIVES,
            )
            is_nuke = event_type == SM5_EVENT_DETONATE_NUKE
            is_penalty = event_type == SM5_EVENT_PENALTY
            is_laserball_block = event_type in (
                LASERBALL_EVENT_BLOCK,
                LASERBALL_EVENT_STEAL,
            )

            is_hit = False
            if (
                is_zap or is_missile or is_resupply or is_laserball_block
            ) and event.target_entity_id == self.entity_id:
                is_hit = True
            elif is_penalty and event.actor_entity_id == self.entity_id:
                is_hit = True
            elif is_nuke:
                actor_id = event.actor_entity_id
                actor_entity = next(
                    (e for e in self.game.entities if e.entity_id == actor_id),
                    None,
                )
                if (
                    actor_entity
                    and actor_entity.type == 'player'
                    and actor_entity.team_index != player_team_idx
                    and actor_entity.category == LFRole.COMMANDER.role_id
                ):
                    is_hit = True

            if not is_hit:
                continue

            if is_laserball_block:
                dur_ms = int(dur_down_s * 1000)
                tint_hex = color_other
            else:
                hp = 1
                for snap_time, players, _ in self.snapshots:
                    if snap_time == event.time:
                        p_state = players.get(self.entity_id)
                        if p_state:
                            hp = p_state.hp
                            break

                is_down = hp == 0
                if is_down:
                    dur_ms = int(dur_down_s * 1000)
                else:
                    dur_ms = int(dur_hp_s * 1000)

                if is_penalty:
                    tint_hex = color_penalty
                elif is_resupply:
                    tint_hex = color_resupplied
                elif is_zap and not is_down:
                    tint_hex = color_zapped_hp
                else:
                    tint_hex = color_other

            self.hit_borders.append(
                LFHitBorderInstance(
                    start_ms=event.time,
                    duration_ms=dur_ms,
                    tint_hex=tint_hex,
                    max_scale=max_scale,
                )
            )

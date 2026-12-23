"""Chapter generator for LF games.

This module analyzes game event timelines and generates consolidated YouTube video chapters
with timestamp markers for key events (nukes, eliminations, base captures, lead changes).

Usage example:
    from lfdata.video import LFChapterGenerator

    generator = LFChapterGenerator(game=game)
    chapters = generator.generate()
    formatted_str = generator.format_youtube_chapters(chapters)
"""

from __future__ import annotations

import dataclasses

from lfdata.model import GameEvent, LFGame, LFRole
from lfdata.model.constants.time import MS_PER_SECOND, SECONDS_PER_MINUTE
from lfdata.model.gametypes.laserball_events import LASERBALL_EVENT_GOAL
from lfdata.model.gametypes.sm5_events import (
    SM5_EVENT_DETONATE_NUKE,
    SM5_EVENT_NUKE_CANCEL,
)
from lfdata.replay import LFReplaySystem
from lfdata.video.constants import (
    CHAPTER_GETTING_READY_THRESHOLD_MS,
    CHAPTER_MULTI_NUKE_WINDOW_MS,
    CHAPTER_SPAN_THRESHOLD_MS,
    DEFAULT_MAX_CHAPTERS,
    DEFAULT_PREGAME_DELAY_MS,
)


@dataclasses.dataclass
class LFChapter:
    """Dataclass holding a timestamped chapter marker.

    Attributes:
        time_ms: Timestamp in milliseconds from the start of the game.
        message: Description text of the chapter event.
        importance: Importance rating integer (from 1 to 5).
    """

    time_ms: int
    message: str
    importance: int


class LFChapterGenerator:
    """Generator for extracting and formatting YouTube video chapters from a game.

    Attributes:
        game: Input LFGame data model instance containing game events.
    """

    def __init__(self, game: LFGame) -> None:
        """Initializes the chapter generator.

        Args:
            game: The LFGame object containing game events and entities.
        """
        self.game = game

    def generate(self) -> list[LFChapter]:
        """Runs replay simulation to collect and filter candidate chapters.

        Calculates transitions and events, applies the 10-second filtering
        and consolidation rules, and limits the list to at most 20 chapters.

        Returns:
            list[LFChapter]: The list of filtered chapter markers.
        """
        candidates = self._collect_candidates()
        consolidated = self._filter_and_consolidate(candidates)
        return self._limit_chapters(
            consolidated, max_chapters=DEFAULT_MAX_CHAPTERS
        )

    def format_youtube_chapters(
        self,
        chapters: list[LFChapter],
        pregame_delay_ms: int = DEFAULT_PREGAME_DELAY_MS,
        render_start_ms: int = 0,
        render_end_ms: int | None = None,
    ) -> str:
        """Formats the list of chapters as a YouTube chapter string.

        Args:
            chapters: The list of chapter markers.
            pregame_delay_ms: Pregame delay in milliseconds to add to
              timestamps.
            render_start_ms: Rendered video start trim offset in ms.
            render_end_ms: Optional rendered video end trim offset in ms.

        Returns:
            str: The YouTube chapter string format.
        """
        r_start = max(0, render_start_ms)
        sorted_ch = sorted(chapters, key=lambda c: c.time_ms)
        has_zero = False
        ch_entries = []
        filtered_chapters: list[LFChapter] = []

        for ch in sorted_ch:
            orig_v_time_ms = ch.time_ms + pregame_delay_ms
            if orig_v_time_ms < r_start:
                continue
            if render_end_ms is not None and orig_v_time_ms >= render_end_ms:
                continue
            v_time_ms = orig_v_time_ms - r_start
            if v_time_ms <= 0:
                has_zero = True
            ch_entries.append((v_time_ms, ch.message))
            filtered_chapters.append(ch)

        effective_pregame_ms = pregame_delay_ms - r_start
        if not has_zero:
            first_name = (
                'Getting Ready'
                if effective_pregame_ms > CHAPTER_GETTING_READY_THRESHOLD_MS
                else 'Game Starts'
            )
            ch_entries.insert(0, (0, first_name))

        if (
            effective_pregame_ms > CHAPTER_GETTING_READY_THRESHOLD_MS
            and (render_end_ms is None or pregame_delay_ms < render_end_ms)
        ):
            has_game_start = any(msg == 'Game Start' for _, msg in ch_entries)
            if not has_game_start:
                inserted = False
                for idx, (t, _) in enumerate(ch_entries):
                    if t >= effective_pregame_ms:
                        ch_entries.insert(
                            idx, (effective_pregame_ms, 'Game Start')
                        )
                        inserted = True
                        break
                if not inserted:
                    ch_entries.append((effective_pregame_ms, 'Game Start'))

        # Check final 20 chapters limit and truncate if necessary
        if len(ch_entries) > DEFAULT_MAX_CHAPTERS:
            # We want to remove the lowest importance ones.
            # Structural chapters (00:00 start / game start) are kept.
            num_structural = len(ch_entries) - len(filtered_chapters)
            limit = max(1, DEFAULT_MAX_CHAPTERS - num_structural)
            limited_original = self._limit_chapters(
                filtered_chapters, max_chapters=limit
            )
            return self.format_youtube_chapters(
                limited_original,
                pregame_delay_ms=pregame_delay_ms,
                render_start_ms=r_start,
                render_end_ms=render_end_ms,
            )

        formatted_lines = []
        for v_time_ms, msg in ch_entries:
            total_sec = max(0, v_time_ms // MS_PER_SECOND)
            mins = total_sec // SECONDS_PER_MINUTE
            secs = total_sec % SECONDS_PER_MINUTE
            formatted_lines.append(f'{mins:02d}:{secs:02d} {msg}')

        return '\n'.join(formatted_lines)

    def _collect_candidates(self) -> list[LFChapter]:
        """Collects all initial chapter candidates from game playback.

        Differentiates between Laserball and SM5 game types to apply the
        appropriate candidate collection rules.

        Returns:
            list[LFChapter]: Collected initial chapter candidates.
        """
        if self.game.is_laserball:
            return self._collect_laserball_candidates()
        return self._collect_sm5_candidates()

    def _classify_laserball_goal(
        self,
        actor_name: str,
        team_name: str,
        score_before: int,
        score_after: int,
        max_other_before: int,
        max_other_after: int,
    ) -> tuple[str, int]:
        """Classifies a goal event into a message and importance level.

        Args:
            actor_name: The name of the player who scored.
            team_name: The name of the scoring team.
            score_before: Team score before the goal.
            score_after: Team score after the goal.
            max_other_before: Opponent leading score before the goal.
            max_other_after: Opponent leading score after the goal.

        Returns:
            tuple[str, int]: A tuple containing the chapter message string
              and the importance rating integer (1 to 4).
        """
        # 1. Team reaches a goal count that is a multiple of 5
        if score_after % 5 == 0 and score_after > 0 and score_before % 5 != 0:
            return f'{team_name} reaches {score_after} goals', 4

        # 2. Player scored a goal putting their team in the lead
        if score_before <= max_other_before and score_after > max_other_after:
            return f'{actor_name} scores, putting {team_name} in the lead', 3

        # 3. Player scored a goal tying the game
        if score_before < max_other_before and score_after == max_other_after:
            return f'{actor_name} scores, tying the game', 2

        # 4. A player scored a goal
        return f'{actor_name} scores a goal', 1

    def _collect_laserball_candidates(self) -> list[LFChapter]:
        """Collects candidate chapters from Laserball game events.

        Evaluates goal events and assigns importance rankings based on
        game milestones and score changes.

        Returns:
            list[LFChapter]: Candidate chapter markers.
        """
        candidates: list[LFChapter] = []
        replay = LFReplaySystem(self.game)
        sorted_events = sorted(self.game.events, key=lambda e: e.time)

        for event in sorted_events:
            for player in replay.game_state.players.values():
                player.update_downtime(event.time)

            if event.event_type != LASERBALL_EVENT_GOAL:
                replay._dispatch_event(event)
                replay.game_state.update_team_scores_and_rankings()
                continue

            actor = replay.game_state.players.get(event.actor_entity_id)
            actor_name = replay.entity_names.get(
                event.actor_entity_id, event.actor_entity_id
            )
            scoring_team = (
                replay.game_state.teams.get(actor.team_index) if actor else None
            )

            score_before = scoring_team.score if scoring_team else 0
            other_before = [
                t.score
                for t in replay.game_state.teams.values()
                if scoring_team is None
                or t.team_index != scoring_team.team_index
            ]
            max_other_before = max(other_before) if other_before else 0

            replay._dispatch_event(event)
            replay.game_state.update_team_scores_and_rankings()

            score_after = scoring_team.score if scoring_team else 0
            other_after = [
                t.score
                for t in replay.game_state.teams.values()
                if scoring_team is None
                or t.team_index != scoring_team.team_index
            ]
            max_other_after = max(other_after) if other_after else 0
            team_name = scoring_team.name if scoring_team else 'Team'

            msg, importance = self._classify_laserball_goal(
                actor_name=actor_name,
                team_name=team_name,
                score_before=score_before,
                score_after=score_after,
                max_other_before=max_other_before,
                max_other_after=max_other_after,
            )
            candidates.append(
                LFChapter(
                    time_ms=event.time,
                    message=msg,
                    importance=importance,
                )
            )

        return candidates

    def _collect_sm5_candidates(self) -> list[LFChapter]:
        """Collects initial chapter candidates from SM5 game playback.

        Returns:
            list[LFChapter]: Collected initial chapter candidates.
        """
        candidates: list[LFChapter] = []
        replay = LFReplaySystem(self.game)
        sorted_events = sorted(self.game.events, key=lambda e: e.time)

        # Pre-populate initial player roles and lives
        lives_before = {
            pid: p.lives for pid, p in replay.game_state.players.items()
        }

        # Track nuke detonate events separately along with any team eliminations
        nuke_detonations: list[tuple[GameEvent, str, list[str]]] = []

        for event in sorted_events:
            for player in replay.game_state.players.values():
                player.update_downtime(event.time)

            lives_before = {
                pid: p.lives for pid, p in replay.game_state.players.items()
            }

            active_teams_before = {
                t_idx: any(
                    p.lives > 0
                    for p in replay.game_state.players.values()
                    if p.team_index == t_idx
                )
                for t_idx in replay.game_state.teams
            }

            description = replay._dispatch_event(event)
            replay.game_state.update_team_scores_and_rankings()

            active_teams_after = {
                t_idx: any(
                    p.lives > 0
                    for p in replay.game_state.players.values()
                    if p.team_index == t_idx
                )
                for t_idx in replay.game_state.teams
            }

            newly_eliminated_teams = [
                replay.game_state.teams[t_idx].name
                for t_idx in replay.game_state.teams
                if active_teams_before.get(t_idx, False)
                and not active_teams_after.get(t_idx, False)
            ]
            team_elim_str = ''.join(
                f', {self._get_team_short_name(t_name)} team eliminated'
                for t_name in newly_eliminated_teams
            )

            # 1. Check player state changes
            for pid, player in replay.game_state.players.items():
                old_lives = lives_before.get(pid, 0)
                new_lives = player.lives
                p_name = replay.entity_names.get(pid, pid)

                if old_lives > 0 and new_lives == 0:
                    if player.role == LFRole.MEDIC:
                        candidates.append(
                            LFChapter(
                                time_ms=event.time,
                                message=f'{p_name} eliminated{team_elim_str}',
                                importance=5,
                            )
                        )
                    elif player.role == LFRole.COMMANDER:
                        candidates.append(
                            LFChapter(
                                time_ms=event.time,
                                message=f'{p_name} eliminated{team_elim_str}',
                                importance=4,
                            )
                        )
                    else:
                        candidates.append(
                            LFChapter(
                                time_ms=event.time,
                                message=f'{p_name} eliminated{team_elim_str}',
                                importance=2,
                            )
                        )
                elif (
                    player.role == LFRole.MEDIC
                    and old_lives > 10
                    and 0 < new_lives <= 10
                ):
                    candidates.append(
                        LFChapter(
                            time_ms=event.time,
                            message=f'Medic {p_name} has {new_lives} lives left{team_elim_str}',
                            importance=1,
                        )
                    )

            # 2. Check nuke events
            if event.event_type == SM5_EVENT_NUKE_CANCEL:
                candidates.append(
                    LFChapter(
                        time_ms=event.time,
                        message=f'{description}{team_elim_str}',
                        importance=3,
                    )
                )
            elif event.event_type == SM5_EVENT_DETONATE_NUKE:
                nuke_detonations.append(
                    (event, description, newly_eliminated_teams)
                )

        # Group and process nuke detonations by commander
        detonations_by_actor: dict[
            str, list[tuple[GameEvent, str, list[str]]]
        ] = {}
        for ev, desc, elim_teams in nuke_detonations:
            actor_id = ev.actor_entity_id
            if not actor_id:
                team_elim_str = ''.join(
                    f', {self._get_team_short_name(t_name)} team eliminated'
                    for t_name in elim_teams
                )
                candidates.append(
                    LFChapter(
                        time_ms=ev.time,
                        message=f'{desc}{team_elim_str}',
                        importance=3,
                    )
                )
                continue
            detonations_by_actor.setdefault(actor_id, []).append(
                (ev, desc, elim_teams)
            )

        for actor_id, evs in detonations_by_actor.items():
            sorted_evs = sorted(evs, key=lambda x: x[0].time)
            sequences: list[list[tuple[GameEvent, str, list[str]]]] = []
            current_seq: list[tuple[GameEvent, str, list[str]]] = []
            for ev, desc, elim_teams in sorted_evs:
                if not current_seq:
                    current_seq.append((ev, desc, elim_teams))
                else:
                    prev_ev, _, _ = current_seq[-1]
                    if ev.time - prev_ev.time <= CHAPTER_MULTI_NUKE_WINDOW_MS:
                        current_seq.append((ev, desc, elim_teams))
                    else:
                        sequences.append(current_seq)
                        current_seq = [(ev, desc, elim_teams)]
            if current_seq:
                sequences.append(current_seq)

            for seq in sequences:
                seq_elim_teams: list[str] = []
                for _, _, elim_teams in seq:
                    for t_name in elim_teams:
                        if t_name not in seq_elim_teams:
                            seq_elim_teams.append(t_name)
                team_elim_str = ''.join(
                    f', {self._get_team_short_name(t_name)} team eliminated'
                    for t_name in seq_elim_teams
                )

                if len(seq) == 1:
                    ev, desc, _ = seq[0]
                    candidates.append(
                        LFChapter(
                            time_ms=ev.time,
                            message=f'{desc}{team_elim_str}',
                            importance=3,
                        )
                    )
                else:
                    first_ev, _, _ = seq[0]
                    actor_name = replay.entity_names.get(actor_id, actor_id)
                    suffix = self._get_multi_nuke_suffix(len(seq))
                    msg = f'Commander {actor_name} {suffix}{team_elim_str}'
                    candidates.append(
                        LFChapter(
                            time_ms=first_ev.time,
                            message=msg,
                            importance=3,
                        )
                    )

        return candidates

    def _get_team_short_name(self, name: str) -> str:
        """Returns the short team name without 'Team' suffix if present.

        Args:
            name: The full team name.

        Returns:
            str: The short team name.
        """
        if name.endswith(' Team'):
            return name[:-5]
        return name

    def _get_multi_nuke_suffix(self, count: int) -> str:
        """Returns the suffix for multiple nuke detonations.

        Args:
            count: The number of nukes detonated.

        Returns:
            str: The multi-nuke description suffix.
        """
        nuke_count_names = {
            2: 'double-nukes',
            3: 'triple-nukes',
            4: 'quad-nukes',
            5: 'penta-nukes',
            6: 'hexa-nukes',
            7: 'hepta-nukes',
            8: 'octa-nukes',
        }
        return nuke_count_names.get(count, f'{count}-nukes')

    def _parse_elimination_message(
        self, msg: str
    ) -> tuple[list[str], list[str]] | None:
        """Parses an elimination message into player names and team eliminations.

        Args:
            msg: The chapter message string.

        Returns:
            tuple[list[str], list[str]] | None: (player_names, team_eliminations)
              or None if not a player elimination message.
        """
        parts = msg.split(', ')
        main_part = parts[0]
        team_elims = [
            p.removesuffix(' team eliminated')
            for p in parts[1:]
            if p.endswith(' team eliminated')
        ]

        if main_part.endswith(' eliminated'):
            name_section = main_part.removesuffix(' eliminated')
            names = self._split_player_names(name_section)
            return names, team_elims
        return None

    def _split_player_names(self, text: str) -> list[str]:
        """Splits a combined name string into individual names.

        Args:
            text: Combined names string (e.g. 'David and John').

        Returns:
            list[str]: Individual player names.
        """
        text = text.replace(', and ', ', ').replace(' and ', ', ')
        names = [n.strip() for n in text.split(',') if n.strip()]
        return names

    def _format_player_names(self, names: list[str]) -> str:
        """Formats a list of player names into an English list string.

        Args:
            names: List of player names.

        Returns:
            str: Formatted names string.
        """
        if not names:
            return ''
        if len(names) == 1:
            return names[0]
        if len(names) == 2:
            return f'{names[0]} and {names[1]}'
        return f'{", ".join(names[:-1])}, and {names[-1]}'

    def _combine_chapter_messages(self, msg1: str, msg2: str) -> str:
        """Combines two chapter messages, formatting eliminations with 'and'.

        Args:
            msg1: The first chapter message.
            msg2: The second chapter message.

        Returns:
            str: The combined message.
        """
        parsed1 = self._parse_elimination_message(msg1)
        parsed2 = self._parse_elimination_message(msg2)

        if parsed1 is not None and parsed2 is not None:
            names1, teams1 = parsed1
            names2, teams2 = parsed2

            combined_names = list(names1)
            for n in names2:
                if n not in combined_names:
                    combined_names.append(n)

            combined_teams = list(teams1)
            for t in teams2:
                if t not in combined_teams:
                    combined_teams.append(t)

            names_str = self._format_player_names(combined_names)
            team_suffix = ''.join(
                f', {t} team eliminated' for t in combined_teams
            )
            return f'{names_str} eliminated{team_suffix}'

        return f'{msg1}, {msg2}'

    def _filter_and_consolidate(
        self, chapters: list[LFChapter]
    ) -> list[LFChapter]:
        """Filters and consolidates chapters using the 10-second rule.

        Args:
            chapters: List of initial candidate chapters.

        Returns:
            list[LFChapter]: The filtered and consolidated chapters.
        """
        current = sorted(chapters, key=lambda c: c.time_ms)

        while True:
            conflict_found = False
            for i in range(len(current) - 1):
                c1 = current[i]
                c2 = current[i + 1]

                if abs(c1.time_ms - c2.time_ms) <= CHAPTER_SPAN_THRESHOLD_MS:
                    conflict_found = True
                    parsed1 = self._parse_elimination_message(c1.message)
                    parsed2 = self._parse_elimination_message(c2.message)

                    if parsed1 is not None and parsed2 is not None:
                        combined_msg = self._combine_chapter_messages(
                            c1.message, c2.message
                        )
                        combined_ch = LFChapter(
                            time_ms=min(c1.time_ms, c2.time_ms),
                            message=combined_msg,
                            importance=max(c1.importance, c2.importance),
                        )
                        current[i] = combined_ch
                        current.pop(i + 1)
                    elif c1.importance != c2.importance:
                        if c1.importance < c2.importance:
                            current.pop(i)
                        else:
                            current.pop(i + 1)
                    else:
                        combined_msg = self._combine_chapter_messages(
                            c1.message, c2.message
                        )
                        combined_ch = LFChapter(
                            time_ms=min(c1.time_ms, c2.time_ms),
                            message=combined_msg,
                            importance=c1.importance,
                        )
                        current[i] = combined_ch
                        current.pop(i + 1)
                    break
            if not conflict_found:
                break

        return current

    def _limit_chapters(
        self, chapters: list[LFChapter], max_chapters: int = 20
    ) -> list[LFChapter]:
        """Limits the total number of chapters to max_chapters.

        Args:
            chapters: List of chapters to limit.
            max_chapters: Maximum allowed number of chapters.

        Returns:
            list[LFChapter]: The limited list of chapters.
        """
        if len(chapters) <= max_chapters:
            return chapters

        elim_sorted = sorted(chapters, key=lambda c: (c.importance, -c.time_ms))
        num_to_eliminate = len(chapters) - max_chapters
        kept_chapters = elim_sorted[num_to_eliminate:]
        return sorted(kept_chapters, key=lambda c: c.time_ms)

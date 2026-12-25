"""Classes representing the state of players, teams, and the game during a replay.

This module provides mutable state containers (`LFReplayPlayerState`, `LFReplayTeamState`,
and `LFReplayGameState`) for tracking active player statistics, team scores, and overall
game status during playback simulation.

Usage example:
    from lfdata.replay.state import LFReplayGameState, LFReplayPlayerState
    from lfdata.model import LFRole

    pstate = LFReplayPlayerState(entity_id='P1', role=LFRole.COMMANDER, team_index=0)
    print(f'Player {pstate.entity_id} starting lives: {pstate.lives}')
"""

from lfdata.model import (
    LFRole,
    PlayerAmmoHistory,
    PlayerLivesHistory,
    PlayerMissilesHistory,
    PlayerStateHistory,
)
from lfdata.model.constants.tdf import LFPlayerState
from lfdata.model.gametypes.laserball_constants import (
    LASERBALL_CLEAR_STEAL_SCORE_MULTIPLIER,
    LASERBALL_GOAL_SCORE_MULTIPLIER,
    LASERBALL_STAT_CAP,
)
from lfdata.model.gametypes.sm5_constants import (
    DEFAULT_BOOST_GRACE_PERIOD_MS,
    SM5_DOWNTIME_RESETTABLE_MS,
    SM5_DOWNTIME_SAFE_MS,
    SM5_DOWNTIME_TOTAL_MS,
    SM5_MAX_SPECIAL_POINTS,
)


class LFReplayPlayerState:
    """Mutable snapshot of a single player entity during game replay.

    Attributes:
        entity_id: Entity ID string of the player.
        role: LFRole enum of the player, or None for Laserball.
        team_index: Team index integer assigned to the player.
        lives: Current remaining lives count.
        shots: Current remaining shots count.
        missiles: Current remaining missiles count.
        score: Current player score integer.
        special_points: Property returning special points value.
        max_hp: Maximum hit points (shields) integer.
        hp: Current hit points integer.
        downtime_ends_at_ms: Timestamp in milliseconds when downtime ends.
        resettable_starts_at_ms: Timestamp in milliseconds when resettable status starts.
        just_went_down_at_ms: Optional timestamp in milliseconds when player went down.
        captured_bases: Set of captured base entity ID strings.
        nuke_activated_at_ms: Optional timestamp in milliseconds when nuke was activated.
        nuke_cancel_details: Optional LFNukeCancelDetails instance.
        state_history: List of PlayerStateHistory entries.
        lives_history: Optional list of PlayerLivesHistory entries.
        has_authoritative_lives: Flag indicating authoritative type 11 history.
        ammo_history: Optional list of PlayerAmmoHistory entries.
        has_authoritative_ammo: Flag indicating authoritative type 12 history.
        missiles_history: Optional list of PlayerMissilesHistory entries.
        has_authoritative_missiles: Flag indicating type 13 history.
        times_zapped: Times player was zapped.
        times_zapped_opponents: Times player zapped players on other teams.
        times_zapped_someone: Deprecated alias for times_zapped_opponents.
        hit_diff: Property returning ratio of opponent zaps to times zapped.
        shots_fired: Total shots fired count.
        shots_hit: Total shots landed on targets count.
        missiles_fired: Total missiles fired count.
        missiles_hit: Total missiles landed on targets count.
        medic_hits: Enemy medic hits count.
        own_medic_hits: Own medic hits count.
        medic_nukes: Lives taken from enemy medics by nukes count.
    """

    def __init__(
        self,
        entity_id: str,
        role: LFRole | None,
        team_index: int,
        state_history: list[PlayerStateHistory] | None = None,
        lives_history: list[PlayerLivesHistory] | None = None,
        has_authoritative_lives: bool = False,
        ammo_history: list[PlayerAmmoHistory] | None = None,
        has_authoritative_ammo: bool = False,
        missiles_history: list[PlayerMissilesHistory] | None = None,
        has_authoritative_missiles: bool = False,
    ) -> None:
        """Initializes the player state with role-based start values.

        Args:
            entity_id: The ID of the game entity.
            role: The LFRole enum representing the player's role, or None.
            team_index: The team index the player belongs to.
            state_history: Optional list of authoritative state history entries
                parsed from type 9 records.
            lives_history: Optional list of authoritative lives history entries
                parsed from type 11 records.
            has_authoritative_lives: Whether authoritative type 11 records exist.
            ammo_history: Optional list of authoritative ammo history entries
                parsed from type 12 records.
            has_authoritative_ammo: Whether authoritative type 12 records exist.
            missiles_history: Optional list of authoritative missiles history
                entries parsed from type 13 records.
            has_authoritative_missiles: Whether authoritative type 13 records
                exist.
        """
        self.entity_id = entity_id
        self.role = role
        self.team_index = team_index
        self.lives_history: list[PlayerLivesHistory] | None = lives_history
        self.has_authoritative_lives: bool = has_authoritative_lives or bool(
            lives_history
        )
        if self.has_authoritative_lives:
            self.lives = self.get_lives_at(0)
        else:
            self.lives = role.start_lives if role else 0
        self.ammo_history: list[PlayerAmmoHistory] | None = ammo_history
        self.has_authoritative_ammo: bool = has_authoritative_ammo or bool(
            ammo_history
        )
        if self.has_authoritative_ammo:
            self.shots = self.get_shots_at(0)
        else:
            self.shots = role.start_shots if role else 0
        self.missiles_history: list[PlayerMissilesHistory] | None = (
            missiles_history
        )
        self.has_authoritative_missiles: bool = (
            has_authoritative_missiles or bool(missiles_history)
        )
        if self.has_authoritative_missiles:
            self.missiles = self.get_missiles_at(0)
        else:
            self.missiles = role.start_missiles if role else 0
        self.score = 0
        self._special_points = 0
        self.max_hp = role.max_hp if role else 0
        self.hp = role.max_hp if role else 0
        self.downtime_ends_at_ms = 0
        self.resettable_starts_at_ms = 0
        self.just_went_down_at_ms: int | None = None
        self._last_authoritative_state: int | None = None
        self._resettable_replenished: bool = False
        self.captured_bases: set[str] = set()
        self.has_rapid_fire = False
        self.nukes_activated: int = 0
        self.nukes_detonated: int = 0
        self.nuke_cancels: int = 0
        self.own_nuke_cancels: int = 0
        self.penalties: int = 0
        self.times_zapped: int = 0
        self.times_zapped_opponents: int = 0
        self.shots_fired: int = 0
        self.shots_hit: int = 0
        self.missiles_fired: int = 0
        self.missiles_hit: int = 0
        self.medic_hits: int = 0
        self.own_medic_hits: int = 0
        self.medic_nukes: int = 0
        self.state_history: list[PlayerStateHistory] | None = state_history

        # Laserball specific tracking
        self.has_ball: bool = False
        self.goals: int = 0
        self.assists: int = 0
        self.passes: int = 0
        self.steals: int = 0
        self.clears: int = 0
        self.blocks: int = 0
        self.times_blocked: int = 0

    @property
    def has_authoritative_state(self) -> bool:
        """Returns True if authoritative type 9 state history is present."""
        return bool(self.state_history)

    def get_lives_at(self, current_time_ms: int) -> int:
        """Returns the player's authoritative lives at current_time_ms.

        Args:
            current_time_ms: Timestamp in milliseconds.

        Returns:
            int: Remaining lives at the specified timestamp.
        """
        if not self.lives_history:
            return self.role.start_lives if self.role else 0
        latest_lives: int = self.role.start_lives if self.role else 0
        for entry in self.lives_history:
            if entry.time <= current_time_ms:
                latest_lives = entry.lives
            else:
                break
        return latest_lives

    def update_lives(self, current_time_ms: int) -> None:
        """Updates remaining lives based on authoritative history if available.

        Args:
            current_time_ms: The current millisecond timestamp.
        """
        if self.has_authoritative_lives:
            self.lives = self.get_lives_at(current_time_ms)

    @property
    def has_authoritative_shots(self) -> bool:
        """Returns True if authoritative type 12 ammo history is present."""
        return self.has_authoritative_ammo

    def get_shots_at(self, current_time_ms: int) -> int:
        """Returns the player's authoritative shots at current_time_ms.

        Args:
            current_time_ms: Timestamp in milliseconds.

        Returns:
            int: Remaining shots at the specified timestamp.
        """
        if not self.ammo_history:
            return self.role.start_shots if self.role else 0
        latest_shots: int = self.role.start_shots if self.role else 0
        for entry in self.ammo_history:
            if entry.time <= current_time_ms:
                latest_shots = entry.shots
            else:
                break
        return latest_shots

    def get_ammo_at(self, current_time_ms: int) -> int:
        """Returns the player's authoritative ammo at current_time_ms.

        Args:
            current_time_ms: Timestamp in milliseconds.

        Returns:
            int: Remaining ammo at the specified timestamp.
        """
        return self.get_shots_at(current_time_ms)

    def update_shots(self, current_time_ms: int) -> None:
        """Updates remaining shots based on authoritative history if available.

        Args:
            current_time_ms: The current millisecond timestamp.
        """
        if self.has_authoritative_ammo:
            self.shots = self.get_shots_at(current_time_ms)

    def update_ammo(self, current_time_ms: int) -> None:
        """Updates remaining ammo based on authoritative history if available.

        Args:
            current_time_ms: The current millisecond timestamp.
        """
        self.update_shots(current_time_ms)

    def get_missiles_at(self, current_time_ms: int) -> int:
        """Returns the player's authoritative missiles at current_time_ms.

        Args:
            current_time_ms: Timestamp in milliseconds.

        Returns:
            int: Remaining missiles at the specified timestamp.
        """
        if not self.missiles_history:
            return self.role.start_missiles if self.role else 0
        latest_missiles: int = self.role.start_missiles if self.role else 0
        for entry in self.missiles_history:
            if entry.time <= current_time_ms:
                latest_missiles = entry.missiles
            else:
                break
        return latest_missiles

    def update_missiles(self, current_time_ms: int) -> None:
        """Updates remaining missiles based on authoritative history.

        Args:
            current_time_ms: The current millisecond timestamp.
        """
        if self.has_authoritative_missiles:
            self.missiles = self.get_missiles_at(current_time_ms)

    def get_state_at(self, current_time_ms: int) -> int:
        """Returns the player's authoritative state at current_time_ms.

        State values:
        - 0: Player is up (LFPlayerState.UP)
        - 3: Player is down and not resettable (LFPlayerState.DOWN)
        - 2: Player is resettable (LFPlayerState.RESETTABLE)

        Args:
            current_time_ms: Timestamp in milliseconds.

        Returns:
            int: 0 if up, 3 if down and not resettable, 2 if resettable.
        """
        if not self.state_history:
            return LFPlayerState.UP
        latest_state: int = LFPlayerState.UP
        for entry in self.state_history:
            if entry.time <= current_time_ms:
                latest_state = entry.state
            else:
                break
        return latest_state

    def is_eliminated(self) -> bool:
        """Returns True if the player has no lives left and is out of the
        game.
        """
        if self.role is None:
            return False
        return self.lives <= 0

    def is_down(self, current_time_ms: int) -> bool:
        """Returns True if the player is currently deactivated / down.

        Args:
            current_time_ms: The current millisecond timestamp.

        Returns:
            bool: True if the player is currently down, False otherwise.
        """
        if self.has_authoritative_state:
            return self.get_state_at(current_time_ms) in (
                LFPlayerState.RESETTABLE,
                LFPlayerState.DOWN,
            )
        return current_time_ms < self.downtime_ends_at_ms

    def is_resettable(self, current_time_ms: int) -> bool:
        """Returns True if the player is currently in a resettable down state.

        Args:
            current_time_ms: The current millisecond timestamp.

        Returns:
            bool: True if resettable down state, False otherwise.
        """
        if self.has_authoritative_state:
            return (
                self.get_state_at(current_time_ms) == LFPlayerState.RESETTABLE
            )
        return (
            self.is_down(current_time_ms)
            and current_time_ms >= self.resettable_starts_at_ms
        )

    def get_down_start_time_ms(self, current_time_ms: int) -> int | None:
        """Returns the timestamp when current down state started, if down.

        Args:
            current_time_ms: The current millisecond timestamp.

        Returns:
            int | None: Down start timestamp in ms, or None if not down.
        """
        if self.has_authoritative_state:
            if not self.state_history:
                return None
            down_start: int | None = None
            for entry in self.state_history:
                if entry.time > current_time_ms:
                    break
                if entry.state in (
                    LFPlayerState.RESETTABLE,
                    LFPlayerState.DOWN,
                ):
                    if down_start is None:
                        down_start = entry.time
                else:
                    down_start = None
            return down_start
        return self.just_went_down_at_ms

    def can_receive_resupply(
        self,
        current_time_ms: int,
        grace_period_ms: int = DEFAULT_BOOST_GRACE_PERIOD_MS,
    ) -> bool:
        """Checks if the player can receive resupply or team boost.

        A player is eligible to receive resupply if they are not down, or if
        they transitioned to down within the configurable grace period.

        Args:
            current_time_ms: The current millisecond timestamp.
            grace_period_ms: Grace period in milliseconds (defaults to 700,
                representing 0.7 seconds).

        Returns:
            bool: True if eligible, False otherwise.
        """
        if self.is_eliminated():
            return False
        if not self.is_down(current_time_ms):
            return True
        down_start = self.get_down_start_time_ms(current_time_ms)
        if down_start is not None:
            elapsed_ms = current_time_ms - down_start
            return 0 <= elapsed_ms <= grace_period_ms
        return False

    def _compute_authoritative_downtime_ms(
        self, current_time_ms: int
    ) -> tuple[int, int]:
        """Calculates resettable start and downtime expiration from history.

        Inspects the player state history timeline around the given timestamp
        to determine when the player transitions into a resettable state and
        when downtime completely expires.

        Args:
            current_time_ms: The current millisecond timestamp.

        Returns:
            tuple[int, int]: Tuple containing resettable_starts_at_ms and
                downtime_ends_at_ms.
        """
        if not self.state_history:
            return 0, 0

        curr_idx = -1
        for i, entry in enumerate(self.state_history):
            if entry.time <= current_time_ms:
                curr_idx = i
            else:
                break

        if curr_idx == -1:
            return 0, 0

        curr_entry = self.state_history[curr_idx]
        if curr_entry.state not in (
            LFPlayerState.DOWN,
            LFPlayerState.RESETTABLE,
        ):
            return 0, 0

        if curr_entry.state == LFPlayerState.DOWN:
            resettable_start_ms = curr_entry.time + SM5_DOWNTIME_SAFE_MS
            downtime_end_ms = curr_entry.time + SM5_DOWNTIME_TOTAL_MS
            if curr_idx + 1 < len(self.state_history):
                next_entry = self.state_history[curr_idx + 1]
                if next_entry.state == LFPlayerState.RESETTABLE:
                    resettable_start_ms = next_entry.time
                    if (
                        curr_idx + 2 < len(self.state_history)
                        and self.state_history[curr_idx + 2].state
                        == LFPlayerState.UP
                    ):
                        downtime_end_ms = self.state_history[curr_idx + 2].time
                    else:
                        downtime_end_ms = (
                            resettable_start_ms + SM5_DOWNTIME_RESETTABLE_MS
                        )
            return resettable_start_ms, downtime_end_ms

        # LFPlayerState.RESETTABLE
        resettable_start_ms = curr_entry.time
        downtime_end_ms = curr_entry.time + SM5_DOWNTIME_RESETTABLE_MS
        if curr_idx + 1 < len(self.state_history):
            next_entry = self.state_history[curr_idx + 1]
            if next_entry.state == LFPlayerState.UP:
                downtime_end_ms = next_entry.time
        return resettable_start_ms, downtime_end_ms

    def reset_downtime_replenish(self) -> None:
        """Marks that HP has not yet been replenished for current downtime."""
        self._resettable_replenished = False

    def update_downtime(self, current_time_ms: int) -> None:
        """Restores player's HP on resettable/up, or zeroes HP while safe down.

        Args:
            current_time_ms: The current millisecond timestamp.
        """
        if self.is_eliminated():
            self.hp = 0
            self.downtime_ends_at_ms = 0
            self.resettable_starts_at_ms = 0
            self._last_authoritative_state = None
            self._resettable_replenished = False
            return
        if self.has_authoritative_state:
            state = self.get_state_at(current_time_ms)
            if state == LFPlayerState.UP:
                if (
                    self._last_authoritative_state == LFPlayerState.DOWN
                    or self.hp == 0
                ):
                    self.hp = self.max_hp
                self.downtime_ends_at_ms = 0
                self.resettable_starts_at_ms = 0
                self.just_went_down_at_ms = None
                self._last_authoritative_state = LFPlayerState.UP
            elif state == LFPlayerState.RESETTABLE:
                if self._last_authoritative_state != LFPlayerState.RESETTABLE:
                    self.hp = self.max_hp
                self._last_authoritative_state = LFPlayerState.RESETTABLE
                (
                    self.resettable_starts_at_ms,
                    self.downtime_ends_at_ms,
                ) = self._compute_authoritative_downtime_ms(current_time_ms)
            else:
                self.hp = 0
                self._last_authoritative_state = LFPlayerState.DOWN
                (
                    self.resettable_starts_at_ms,
                    self.downtime_ends_at_ms,
                ) = self._compute_authoritative_downtime_ms(current_time_ms)
        else:
            if self.role is not None:
                if self.downtime_ends_at_ms > 0:
                    if current_time_ms >= self.downtime_ends_at_ms:
                        if self.hp == 0:
                            self.hp = self.max_hp
                        self.downtime_ends_at_ms = 0
                        self.resettable_starts_at_ms = 0
                        self.just_went_down_at_ms = None
                        self._resettable_replenished = False
                    elif (
                        current_time_ms >= self.resettable_starts_at_ms
                        and not self._resettable_replenished
                    ):
                        self.hp = self.max_hp
                        self._resettable_replenished = True
            elif current_time_ms >= self.downtime_ends_at_ms:
                self.just_went_down_at_ms = None

    def resupply_lives_from_medic(self) -> None:
        """Adds lives to player based on role-specific medic resupply values."""
        if (
            self.has_authoritative_lives
            or self.is_eliminated()
            or self.role is None
        ):
            return
        self.lives = min(
            self.role.max_lives, self.lives + self.role.medic_lives_gain
        )

    def resupply_shots_from_ammo(self) -> None:
        """Adds shots to player based on role-specific ammo resupply values."""
        if (
            self.has_authoritative_ammo
            or self.is_eliminated()
            or self.role is None
        ):
            return
        self.shots = min(
            self.role.max_shots, self.shots + self.role.ammo_shots_gain
        )

    def calculate_laserball_score(self, penalty_val: int = 0) -> int:
        """Calculates player ranking score based on Laserball rules.

        Goals and assists grant 10,000 points. Clears and steals grant
        100 points (combined up to 99). Blocks grant 1 point (up to 99).
        Penalties incur the mission penalty value.

        Args:
            penalty_val: Penalty point value (e.g. -1000).

        Returns:
            int: The calculated Laserball player score.
        """
        score = (
            (self.goals + self.assists) * LASERBALL_GOAL_SCORE_MULTIPLIER
            + min(LASERBALL_STAT_CAP, self.clears + self.steals)
            * LASERBALL_CLEAR_STEAL_SCORE_MULTIPLIER
            + min(LASERBALL_STAT_CAP, self.blocks)
            + self.penalties * penalty_val
        )
        return score

    @property
    def ranking_score(self) -> int:
        """Returns the composite score used for roster ranking in Laserball.

        Returns:
            int: The calculated Laserball player ranking score.
        """
        return self.calculate_laserball_score()

    @property
    def special_points(self) -> int:
        """Returns the player's special points.

        Gets the number of special points the player currently has.

        Returns:
            int: The current special points, up to 99.
        """
        return self._special_points

    @special_points.setter
    def special_points(self, value: int) -> None:
        """Sets the player's special points, clamped between 0 and 99.

        Sets the number of special points, ensuring it never goes below 0 or
        exceeds 99.

        Args:
            value: The new special points value.
        """
        self._special_points = max(0, min(SM5_MAX_SPECIAL_POINTS, value))

    @property
    def times_zapped_someone(self) -> int:
        """Alias for times_zapped_opponents."""
        return self.times_zapped_opponents

    @times_zapped_someone.setter
    def times_zapped_someone(self, value: int) -> None:
        """Setter for times_zapped_someone alias."""
        self.times_zapped_opponents = value

    @property
    def hit_diff(self) -> float:
        """Returns the player's hit differential (hit diff).

        The hit diff is the number of times the player zapped players on
        other teams divided by the number of times the player got zapped.
        Missiles, nukes, friendly fire, and base hits do not factor into this
        equation. If the player was never zapped, the hit diff is 1.0.

        Returns:
            float: The hit diff ratio, or 1.0 if the player was never zapped.
        """
        if self.times_zapped == 0:
            return 1.0
        return self.times_zapped_opponents / self.times_zapped


class LFReplayTeamState:
    """Mutable snapshot of a single team's score and ranking during game replay.

    Attributes:
        team_index: Team index integer.
        name: Printable name string of the team.
        color_rgb: CSS RGB hex color string.
        score: Cumulative team score integer.
        ranking: Current team rank position integer (1-based).
    """

    def __init__(
        self, team_index: int, name: str, color_rgb: str = '#ffffff'
    ) -> None:
        """Initializes the team state.

        Args:
            team_index: The team index.
            name: The team name.
            color_rgb: The RGB hex color code.
        """
        self.team_index = team_index
        self.name = name
        self.color_rgb = color_rgb
        self.score = 0
        self.ranking = 1


class LFReplayGameState:
    """Overall game state container tracking active players and teams during replay.

    Attributes:
        players: Mapping of entity ID strings to LFReplayPlayerState instances.
        teams: Mapping of team index integers to LFReplayTeamState instances.
    """

    def __init__(
        self,
        players: list[LFReplayPlayerState],
        teams: list[LFReplayTeamState],
        is_laserball: bool = False,
    ) -> None:
        """Initializes the game state.

        Args:
            players: List of player states.
            teams: List of team states.
            is_laserball: Whether this is a Laserball game session.
        """
        self.players = {p.entity_id: p for p in players}
        self.teams = {t.team_index: t for t in teams}
        self.is_laserball = is_laserball

    def update_team_scores_and_rankings(self) -> None:
        """Recalculates team scores and rankings based on player scores."""
        for team in self.teams.values():
            if self.is_laserball:
                team.score = sum(
                    p.goals
                    for p in self.players.values()
                    if p.team_index == team.team_index
                )
            else:
                team.score = sum(
                    p.score
                    for p in self.players.values()
                    if p.team_index == team.team_index
                )

        if self.is_laserball:
            sorted_teams = sorted(
                self.teams.values(),
                key=lambda t: (
                    t.score,
                    sum(
                        p.ranking_score
                        for p in self.players.values()
                        if p.team_index == t.team_index
                    ),
                ),
                reverse=True,
            )
        else:
            sorted_teams = sorted(
                self.teams.values(), key=lambda t: t.score, reverse=True
            )
        for rank, team in enumerate(sorted_teams, 1):
            team.ranking = rank

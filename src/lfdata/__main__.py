"""Main command line interface for the LF data tool.

This module provides the entry point for the `lfdata` command line interface.
It coordinates TDF importing, state inspection, replay printing, state
verification, and video generation capabilities.

Usage example:
    $ lfdata --input_tdf game.tdf --print_replay
    $ lfdata --input_tdf game.tdf --state_at 60000
    $ lfdata --input_tdf game.tdf --video_out output.mp4
"""

import argparse
import sys

from lfdata.importer import TdfImporter
from lfdata.model.gametypes.sm5_constants import DEFAULT_BOOST_GRACE_PERIOD_MS
from lfdata.replay import LFReplaySystem, LFReplayVerifier
from lfdata.startup import StartupVerifier
from lfdata.video.constants import (
    DEFAULT_EXTRA_FOOTAGE_MS,
    DEFAULT_FPS,
    DEFAULT_PREGAME_DELAY_MS,
)

DEFAULT_STATE_INTERVAL_MS: int = 15000


def _print_game_state(replay: LFReplaySystem, time_ms: int) -> None:
    """Prints the complete game state at a specific millisecond timestamp.

    Simulates and formats the current status of all teams and players
    at the given point in time, displaying score, lives, shots, missiles,
    special points, and active/eliminated/down states.

    Args:
        replay: The replay system containing the simulated state.
        time_ms: The millisecond timestamp of the state.
    """
    sorted_teams = sorted(
        replay.game_state.teams.values(), key=lambda t: t.ranking
    )
    print(f'Game State at {time_ms} ms:')
    print('\nTeams:')
    for team in sorted_teams:
        print(f'  Rank {team.ranking}: {team.name} - Score: {team.score}')

    print('\nPlayers:')
    sorted_players = sorted(
        replay.game_state.players.values(),
        key=lambda p: p.score,
        reverse=True,
    )
    for p in sorted_players:
        codename = replay.entity_names.get(p.entity_id, p.entity_id)
        if p.is_eliminated():
            state_str = 'Eliminated'
        elif p.is_down(time_ms):
            state_str = f'Down (until {p.downtime_ends_at_ms} ms)'
        else:
            state_str = 'Active'
        print(
            f'  {codename} ({p.role.display_name}): '
            f'Score={p.score}, Lives={p.lives}, Shots={p.shots}, '
            f'Missiles={p.missiles}, Special Points={p.special_points}, '
            f'State={state_str}'
        )


def main() -> None:
    """Parses command line arguments and runs the LF data tool CLI.

    Executes startup environment checks, parses command-line arguments,
    and dispatches execution to appropriate commands (replay output,
    state query, or video rendering).
    """
    StartupVerifier.check_assets_and_print_cwd()
    if hasattr(sys.stdout, 'reconfigure'):
        sys.stdout.reconfigure(encoding='utf-8')
    parser = argparse.ArgumentParser(
        description='Manage LF data: import from TDF and print replays.'
    )
    parser.add_argument(
        '--input_tdf',
        type=str,
        help='Filename of a TDF file. The data of this file will be read.',
    )
    parser.add_argument(
        '--print_replay',
        action='store_true',
        help='Prints all replay events to the output.',
    )
    parser.add_argument(
        '--state_at',
        type=int,
        help=(
            'Prints the complete game state given at the specific '
            'number of milliseconds into the game.'
        ),
    )
    parser.add_argument(
        '--state_start_ms',
        type=int,
        help='Game time in milliseconds to start printing states.',
    )
    parser.add_argument(
        '--state_end_ms',
        type=int,
        help='Game time in milliseconds to stop printing states.',
    )
    parser.add_argument(
        '--state_interval_ms',
        type=int,
        default=DEFAULT_STATE_INTERVAL_MS,
        help='Interval in milliseconds between printed states.',
    )
    parser.add_argument(
        '--video_player',
        type=str,
        help='The name of the player to focus the video generation on.',
    )
    parser.add_argument(
        '--fps',
        type=int,
        help='FPS for the video generation.',
    )
    parser.add_argument(
        '--video_state_at',
        type=int,
        help=(
            'All UI elements given at the specific number of '
            'milliseconds into the game.'
        ),
    )
    parser.add_argument(
        '--image-outdir',
        type=str,
        default='.',
        help=(
            'Folder to place all output images in. '
            'Defaults to the current directory.'
        ),
    )
    parser.add_argument(
        '--image-at',
        type=int,
        help=(
            'Renders an image to be used at the specific number of '
            'milliseconds into the game. The image will be saved as '
            'a PNG file.'
        ),
    )
    parser.add_argument(
        '--video_start_ms',
        type=int,
        default=0,
        help=(
            'Milliseconds into the game into which to start '
            'generating video frames for. Defaults to 0.'
        ),
    )
    parser.add_argument(
        '--video_end_ms',
        type=int,
        help=(
            'Milliseconds into the game until which to generate '
            'video frames for. If not specified, will generate '
            'frames until 10 seconds after the game is over.'
        ),
    )
    parser.add_argument(
        '--video_out',
        type=str,
        help=(
            'Filename of the video to generate from the images '
            'that were rendered.'
        ),
    )
    parser.add_argument(
        '--alpha_video_out',
        type=str,
        help=(
            'Filename of the alpha-only video to generate. '
            'If set, the main video will contain only RGB channels '
            'and the alpha video will contain only the alpha channel.'
        ),
    )
    parser.add_argument(
        '--no_pipe',
        action='store_true',
        help=(
            'Disable piping raw frame bytes directly to FFmpeg and '
            'write temporary PNG files to disk instead.'
        ),
    )
    parser.add_argument(
        '--config',
        type=str,
        help='Path to a YAML configuration file.',
    )
    parser.add_argument(
        '--pregame_delay_ms',
        type=int,
        help='Pregame delay in milliseconds.',
    )
    parser.add_argument(
        '--chapters_out',
        type=str,
        help='Filename of the text file to write YouTube chapters to.',
    )
    parser.add_argument(
        '--render_start_ms',
        type=int,
        default=0,
        help=(
            'Rendered video start offset in ms for adjusting exported '
            'chapters (defaults to 0).'
        ),
    )
    parser.add_argument(
        '--render_end_ms',
        type=int,
        default=None,
        help=(
            'Optional rendered video end offset in ms for filtering '
            'exported chapters.'
        ),
    )
    parser.add_argument(
        '--verify_tdf_replay',
        action='store_true',
        help=(
            'Follows all events and computes the final status '
            'comparing it to TDF entity_end values.'
        ),
    )

    parser.add_argument(
        '--boost_grace_period_ms',
        type=int,
        default=DEFAULT_BOOST_GRACE_PERIOD_MS,
        help=(
            'Grace period in milliseconds for boost eligibility '
            '(defaults to 700, representing 0.7 seconds).'
        ),
    )
    parser.add_argument(
        '--no-cache',
        action='store_true',
        help='Bypasses disk caching of replay simulation snapshots.',
    )

    args = parser.parse_args()

    if not args.input_tdf:
        parser.print_help()
        sys.exit(1)

    if args.alpha_video_out and not args.video_out:
        parser.error('--alpha_video_out requires --video_out to be specified.')

    importer = TdfImporter(args.input_tdf)
    game = importer.parse()

    if args.verify_tdf_replay:
        verifier = LFReplayVerifier(game)
        success = verifier.verify()
        if not success:
            sys.exit(1)
        sys.exit(0)

    if args.chapters_out:
        from lfdata.video import VideoGenerator
        from lfdata.video.chapter import LFChapterGenerator

        generator = VideoGenerator(game)
        config = generator._load_config(args.config)
        if args.pregame_delay_ms is not None:
            config['pregame_delay_ms'] = args.pregame_delay_ms
        pregame_delay_ms = config.get(
            'pregame_delay_ms', DEFAULT_PREGAME_DELAY_MS
        )

        chapter_gen = LFChapterGenerator(game)
        chapters = chapter_gen.generate()
        youtube_str = chapter_gen.format_youtube_chapters(
            chapters,
            pregame_delay_ms=pregame_delay_ms,
            render_start_ms=args.render_start_ms,
            render_end_ms=args.render_end_ms,
        )

        with open(args.chapters_out, 'w', encoding='utf-8') as f:
            f.write(youtube_str + '\n')

        if not args.video_out:
            sys.exit(0)

    if args.print_replay:
        replay = LFReplaySystem(game)
        records = replay.run()
        for record in records:
            print(f'{record.time_ms:07d}\t{record.description}')

    if args.state_at is not None:
        replay = LFReplaySystem(game)
        replay.run_up_to(args.state_at)
        _print_game_state(replay, args.state_at)

    if args.state_start_ms is not None:
        start_ms = args.state_start_ms
        interval_ms = args.state_interval_ms

        replay = LFReplaySystem(game)
        if args.state_end_ms is not None:
            end_ms = args.state_end_ms
        else:
            sorted_events = sorted(game.events, key=lambda e: e.time)
            mission_end = replay._find_mission_end_ms(sorted_events)
            end_ms = mission_end if mission_end is not None else game.duration
            if end_ms is None:
                end_ms = 0

        current_ms = start_ms
        first = True
        while current_ms <= end_ms:
            if not first:
                print()
            else:
                first = False

            replay.run_up_to(current_ms)
            _print_game_state(replay, current_ms)
            current_ms += interval_ms

    if args.video_state_at is not None:
        from lfdata.video import VideoGenerator, VisualElementGenerator

        generator = VideoGenerator(game)
        config = generator._load_config(args.config)
        if args.pregame_delay_ms is not None:
            config['pregame_delay_ms'] = args.pregame_delay_ms
        hud_gen = VisualElementGenerator(
            game,
            args.video_player,
            config,
            use_cache=not args.no_cache,
        )
        elements = hud_gen.generate_at(args.video_state_at)

        if hud_gen.player_name:
            print(
                f'HUD Elements for player {hud_gen.player_name} '
                f'at {args.video_state_at} ms:'
            )
        else:
            print(f'HUD Elements at {args.video_state_at} ms:')

        for el in elements:
            if el.element_type == 'text':
                coord_str = (
                    f'  [x={el.x}, y={el.y}, '
                    f'align={el.align}, alpha={el.alpha:.2f}]'
                )
                style_str = (
                    f'(font={el.style.font}, style={el.style.style}, '
                    f'size={el.style.size}, color={el.style.color}, '
                    f'bg_color={el.style.background_color})'
                )
                print(f'{coord_str} Text: {el.text} {style_str}')
            elif el.element_type == 'downtime_bar':
                coord_str = (
                    f'  [x={el.x}, y={el.y}, '
                    f'extents={el.extents}, alpha={el.alpha:.2f}]'
                )
                print(
                    f'{coord_str} Downtime Bar: safe_ms={el.safe_ms}, '
                    f'resettable_ms={el.resettable_ms}'
                )
            elif el.element_type == 'team_score_momentum':
                coord_str = (
                    f'  [x={el.x}, y={el.y}, '
                    f'extents={el.extents}, alpha={el.alpha:.2f}]'
                )
                m_data = el.momentum_data
                if m_data is not None:
                    print(
                        f'{coord_str} Team Score Momentum: '
                        f'max_abs_diff={m_data.max_abs_diff}, '
                        f'elapsed_ms={m_data.elapsed_ms}, '
                        f'total_game_ms={m_data.total_game_ms}, '
                        f'scale={m_data.scale}'
                    )
            elif el.element_type == 'scoreboard':
                coord_str = (
                    f'  [x={el.x}, y={el.y}, '
                    f'align={el.align}, alpha={el.alpha:.2f}]'
                )
                style_str = (
                    f'(font={el.style.font}, style={el.style.style}, '
                    f'size={el.style.size})'
                )
                print(f'{coord_str} Scoreboard {style_str}:')
                for team in el.scoreboard_data.teams:
                    team_name = team.team_name
                    rank = team.visual_rank
                    score = team.team_score
                    print(
                        f'    {team_name} '
                        f'(visual_rank={rank:.2f}) - Score: {score}'
                    )
                    header = (
                        f'      {"Player":<20} | '
                        f'{"Role":<12} | '
                        f'{"Score":>6} | '
                        f'{"Lives":>5} | '
                        f'{"Shots":>5} | '
                        f'{"Missiles":>8} | '
                        f'{"Spec":>5}'
                    )
                    print(header)
                    print(f'      {"-" * 79}')
                    for p in team.players:
                        if p.is_eliminated:
                            state_suffix = ' (Eliminated)'
                        elif p.is_down:
                            state_suffix = ' (Down)'
                        else:
                            state_suffix = ''

                        codename_display = p.codename + state_suffix

                        row = (
                            f'      {codename_display:<20} | '
                            f'{p.role_name:<12} | '
                            f'{p.score:>6} | '
                            f'{p.lives:>5} | '
                            f'{p.shots:>5} | '
                            f'{p.missiles:>8} | '
                            f'{p.special_points:>5}'
                        )
                        print(row)
                    print(f'      {"-" * 79}')
                    tot = team.totals
                    total_row = (
                        f'      {"TOTAL":<20} | '
                        f'{"":<12} | '
                        f'{tot.score:>6} | '
                        f'{tot.lives:>5} | '
                        f'{tot.shots:>5} | '
                        f'{tot.missiles:>8} | '
                        f'{tot.special_points:>5}'
                    )
                    print(total_row)

    if args.image_at is not None:
        from pathlib import Path
        from lfdata.video import VideoGenerator, VisualElementGenerator

        generator = VideoGenerator(game)
        config = generator._load_config(args.config)
        if args.video_player:
            config['player_name'] = args.video_player
        if args.pregame_delay_ms is not None:
            config['pregame_delay_ms'] = args.pregame_delay_ms

        hud_gen = VisualElementGenerator(
            game,
            args.video_player,
            config,
            use_cache=not args.no_cache,
        )
        elements = hud_gen.generate_at(args.image_at)
        img = generator._render_frame(elements, args.image_at, config, hud_gen)

        out_dir = Path(args.image_outdir)
        out_dir.mkdir(parents=True, exist_ok=True)
        out_path = out_dir / f'image_at_{args.image_at}.png'
        img.save(out_path)
    elif (
        args.video_player is not None or args.video_out is not None
    ) and args.video_state_at is None:
        from pathlib import Path
        from lfdata.video import VideoGenerator, VisualElementGenerator

        generator = VideoGenerator(game)
        config = generator._load_config(args.config)
        if args.video_player is not None:
            config['player_name'] = args.video_player
        if args.pregame_delay_ms is not None:
            config['pregame_delay_ms'] = args.pregame_delay_ms

        hud_gen = VisualElementGenerator(
            game,
            args.video_player,
            config,
            use_cache=not args.no_cache,
        )

        actual_duration_ms = game.duration
        if hud_gen.game_ended_at_ms is not None:
            actual_duration_ms = hud_gen.game_ended_at_ms
        if actual_duration_ms is None:
            actual_duration_ms = 0

        if args.video_end_ms is not None:
            end_ms = args.video_end_ms
        else:
            if not game.events:
                end_ms = 0
            else:
                pregame_delay_ms = config.get(
                    'pregame_delay_ms', DEFAULT_PREGAME_DELAY_MS
                )
                extra_footage_ms = config.get(
                    'extra_footage_ms', DEFAULT_EXTRA_FOOTAGE_MS
                )
                end_ms = (
                    actual_duration_ms + extra_footage_ms + pregame_delay_ms
                )

        start_ms = args.video_start_ms
        fps = (
            args.fps if args.fps is not None else config.get('fps', DEFAULT_FPS)
        )

        out_dir = Path(args.image_outdir)
        out_dir.mkdir(parents=True, exist_ok=True)

        if args.video_out:
            generator.generate(
                output_path=args.video_out,
                config_path=args.config,
                video_start_ms=start_ms,
                video_end_ms=args.video_end_ms,
                video_player=args.video_player,
                fps=args.fps,
                use_pipe=not args.no_pipe,
                alpha_output_path=args.alpha_video_out,
                pregame_delay_ms=args.pregame_delay_ms,
            )
        else:
            generator._generate_frames(
                temp_path=out_dir,
                start_ms=start_ms,
                end_ms=end_ms,
                fps=fps,
                config=config,
                hud_gen=hud_gen,
            )


if __name__ == '__main__':
    main()

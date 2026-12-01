import heapq
import math
from pathlib import Path
import re
import subprocess
import tempfile
import unittest


ROOT = Path(__file__).resolve().parents[1]
CODE = ROOT / "code"
DATA = ROOT / "sat_data"
SATELLITE_COUNT = 114
LINK_LIMIT = 2000
DISTANCE_LINE = r"\bSat(\d+) {} Sat(\d+) +([\d.]+) km$"


def data_file(directory, satellite_id):
    return directory / f"starlink_distance{satellite_id:03d}.txt"


def run_cli(*args, input_text="", cwd=ROOT):
    return subprocess.run(
        [str(CODE / "main"), *args],
        input=input_text,
        capture_output=True,
        text=True,
        cwd=cwd,
        timeout=10,
    )


class SatelliteGraphCLI(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.positions = {}
        for satellite_id in range(1, SATELLITE_COUNT + 1):
            row = data_file(DATA, satellite_id).read_text().splitlines()[1]
            cls.positions[satellite_id] = tuple(map(float, row.split()[4:7]))

        cls.distances = {}
        cls.neighbors = {satellite_id: {} for satellite_id in cls.positions}
        for source, position in cls.positions.items():
            for target in range(source + 1, SATELLITE_COUNT + 1):
                distance = math.dist(position, cls.positions[target])
                cls.distances[source, target] = distance
                if distance <= LINK_LIMIT:
                    cls.neighbors[source][target] = distance
                    cls.neighbors[target][source] = distance

    def assert_success(self, result):
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(result.stderr, "")
        return result.stdout

    def assert_printed_distance(self, displayed, expected):
        self.assertAlmostEqual(float(displayed), expected, places=3)

    def shortest_distances(self, start):
        distances = {start: 0.0}
        pending = [(0.0, start)]
        while pending:
            distance, source = heapq.heappop(pending)
            if distance != distances[source]:
                continue
            for target, weight in self.neighbors[source].items():
                candidate = distance + weight
                if candidate < distances.get(target, math.inf):
                    distances[target] = candidate
                    heapq.heappush(pending, (candidate, target))
        return distances

    def test_sample_range_and_launch_directories(self):
        for cwd, sample, timestamp in (
            (ROOT, "1", "11:59:28.000"),
            (CODE, "186", "16:47:28.000"),
        ):
            with self.subTest(cwd=cwd, sample=sample):
                output = self.assert_success(run_cli("--sample", sample, cwd=cwd))
                self.assertIn(f"Sample: {sample}/186", output)
                self.assertIn(f"2024-01-01 {timestamp} UTC", output)
                self.assertIn("Satellites: 114", output)

        output = self.assert_success(run_cli(input_text="6\n"))
        sample_match = re.search(r"Sample: (\d+)/186", output)
        self.assertIsNotNone(sample_match, output)
        self.assertIn(int(sample_match[1]), range(1, 187))

    def test_regular_file_does_not_shadow_parent_data_directory(self):
        with tempfile.TemporaryDirectory() as path:
            parent = Path(path)
            (parent / "sat_data").symlink_to(DATA, target_is_directory=True)
            working_directory = parent / "working directory"
            working_directory.mkdir()
            (working_directory / "sat_data").write_text("This file is not a data directory.\n")
            output = self.assert_success(run_cli("--sample", "1", cwd=working_directory))
            self.assertIn("Sample: 1/186", output)
            self.assertIn("Time: 2024-01-01 11:59:28.000 UTC", output)

    def test_pair_distances_are_complete_and_unique(self):
        output = self.assert_success(run_cli("--sample", "1", input_text="1\n6\n"))
        pairs = re.findall(DISTANCE_LINE.format("<->"), output, re.MULTILINE)
        self.assertEqual(len(pairs), len(self.distances))
        self.assertIn(f"Total pairs: {len(self.distances)}", output)
        reported = {(int(source), int(target)): distance for source, target, distance in pairs}
        self.assertEqual(reported.keys(), self.distances.keys())
        for pair, expected in self.distances.items():
            self.assert_printed_distance(reported[pair], expected)

    def test_adjacency_and_selected_satellite_agree(self):
        output = self.assert_success(run_cli("--sample", "1", input_text="2\n3\n114\n6\n"))
        rows = re.findall(r"\bSat(\d+)((?: -> Sat\d+)*| \(no neighbors\))$", output, re.MULTILINE)
        reported = {
            int(source): {int(neighbor) for neighbor in re.findall(r"Sat(\d+)", line)}
            for source, line in rows
        }
        expected = {source: set(neighbors) for source, neighbors in self.neighbors.items()}
        self.assertEqual(len(rows), len(expected))
        self.assertEqual(reported, expected)
        self.assertIn(f"Total links: {sum(map(len, self.neighbors.values())) // 2}", output)

        neighbors = re.findall(DISTANCE_LINE.format("->"), output, re.MULTILINE)
        self.assertEqual(len(neighbors), len(self.neighbors[114]))
        self.assertIn(f"Direct neighbors: {len(neighbors)}", output)
        self.assertEqual({int(target) for _, target, _ in neighbors}, self.neighbors[114].keys())
        for source, target, distance in neighbors:
            self.assertEqual(source, "114")
            self.assert_printed_distance(distance, self.neighbors[114][int(target)])

    def test_dfs_visits_each_reachable_satellite_once_per_query(self):
        output = self.assert_success(run_cli("--sample", "1", input_text="4\n114\n4\n114\n6\n"))
        traversals = output.split("DFS from Sat114:")[1:]
        self.assertEqual(len(traversals), 2)
        expected = self.shortest_distances(114).keys()
        for traversal in traversals:
            visited = list(map(int, re.findall(r"^Visited Sat(\d+)$", traversal, re.MULTILINE)))
            self.assertEqual(visited[0], 114)
            self.assertEqual(len(visited), len(expected))
            self.assertEqual(set(visited), expected)
            self.assertIn(f"Visited satellites: {len(expected)}", traversal)

    def test_shortest_path_distance_hops_and_unreachable_cases(self):
        commands = "5\n114\n11\n5\n114\n1\n5\n114\n114\n6\n"
        output = self.assert_success(run_cli("--sample", "1", input_text=commands))
        total = re.search(r"Shortest distance from Sat114 to Sat011: ([\d.]+) km", output)
        route = re.search(r"Shortest path: (.+)", output)
        self.assertIsNotNone(total, output)
        self.assertIsNotNone(route, output)
        route_ids = list(map(int, re.findall(r"Sat(\d+)", route[1])))
        self.assertEqual((route_ids[0], route_ids[-1]), (114, 11))
        expected = self.shortest_distances(114)
        hop_pairs = list(zip(route_ids, route_ids[1:]))
        hop_distances = [self.neighbors[source][target] for source, target in hop_pairs]
        self.assertAlmostEqual(sum(hop_distances), expected[11], places=9)
        self.assert_printed_distance(total[1], expected[11])
        self.assertIn(f"Hop count: {len(hop_distances)}", output)
        hops = re.findall(DISTANCE_LINE.format("->"), output, re.MULTILINE)
        self.assertEqual([(int(source), int(target)) for source, target, _ in hops], hop_pairs)
        for (_, _, distance), expected_hop in zip(hops, hop_distances):
            self.assert_printed_distance(distance, expected_hop)

        self.assertNotIn(1, expected)
        self.assertIn("No path from Sat114 to Sat001.", output)
        self.assertIn("Shortest distance from Sat114 to Sat114: 0.000 km", output)
        self.assertRegex(output, r"(?m)^Shortest path: Sat114$")
        self.assertIn("Hop count: 0", output)

    def test_invalid_arguments_and_interactive_input(self):
        help_text = self.assert_success(run_cli("--help"))
        for option in ("--sample", "--data-dir", "--max-distance"):
            self.assertIn(option, help_text)

        invalid_args = (
            ("--sample",),
            ("--sample", "0"),
            ("--sample", "187"),
            ("--sample", "1abc"),
            ("--data-dir",),
            ("--max-distance",),
            ("--max-distance", "-0.01"),
            ("--max-distance", "NaN"),
            ("--max-distance", "inf"),
            ("--max-distance", "1e999"),
            ("--max-distance", "1.5junk"),
            ("--unknown",),
        )
        for args in invalid_args:
            with self.subTest(args=args):
                result = run_cli(*args)
                self.assertNotEqual(result.returncode, 0)
                self.assertIn("--help", result.stderr + result.stdout)

        commands = f"junk\n7\n{'9' * 300}\n6\x00ignored\n3\n0\n115\n114\n5\n114\n"
        output = self.assert_success(run_cli("--sample", "1", input_text=commands))
        self.assertIn("Neighbors of Sat114:", output)
        self.assertEqual(output.count("Enter a whole number from"), 6)
        self.assertNotIn("Shortest distance", output)

    def test_missing_and_invalid_snapshot_rows_fail_before_graph_creation(self):
        with tempfile.TemporaryDirectory() as path:
            dataset = Path(path)
            first_source = data_file(DATA, 1).read_text().splitlines()
            first_file = data_file(dataset, 1)
            first_file.write_text("\n".join(first_source[:2]) + "\n")
            second_file = data_file(dataset, 2)
            second_source = data_file(DATA, 2).read_text().splitlines()
            bad_rows = (
                (None, second_file.name),
                ("", "unexpected end of file"),
                ("01 Jan 2024 11:59:28.000 nan 0 0\n", "finite satellite coordinates"),
                ("31 Apr 2024 11:59:28.000 0 0 0\n", "invalid UTC timestamp"),
                ("01 Jan 2024 11:59:28.000 0 0 0\x00junk\n", "NUL"),
                (second_source[2] + "\n", "does not match Sat001"),
            )
            for bad_row, diagnostic in bad_rows:
                with self.subTest(row=bad_row):
                    if bad_row is not None:
                        second_file.write_text(second_source[0] + "\n" + bad_row)
                    result = run_cli("--sample", "1", "--data-dir", str(dataset))
                    self.assertNotEqual(result.returncode, 0)
                    source = second_file.name if bad_row is None else f"{second_file.name}:2:"
                    self.assertIn(source, result.stderr)
                    self.assertIn(diagnostic, result.stderr)
                    self.assertNotIn("Select a mode", result.stdout)

    def test_default_and_custom_link_distance_boundaries(self):
        with tempfile.TemporaryDirectory() as path:
            dataset = Path(path)
            special_positions = {1: 0, 2: 0, 3: 2000, 4: 4000.25}
            for satellite_id in range(1, SATELLITE_COUNT + 1):
                header = data_file(DATA, satellite_id).read_text().splitlines()[0]
                x = special_positions.get(satellite_id, 100000 + satellite_id * 3000)
                data_file(dataset, satellite_id).write_text(f"{header}\n01 Jan 2024 11:59:28.000 {x} 0 0\n")
            args = ("--sample", "1", "--data-dir", str(dataset))
            commands = "3\n1\n5\n1\n2\n5\n1\n4\n6\n"
            output = self.assert_success(run_cli(*args, input_text=commands))
            self.assertIn("Links: 3", output)
            self.assertIn("Direct neighbors: 2", output)
            self.assertRegex(output, r"(?m)\bSat001 -> Sat003 +2000\.000 km$")
            self.assertIn("Shortest distance from Sat001 to Sat002: 0.000 km", output)
            self.assertIn("Shortest path: Sat001 -> Sat002", output)
            self.assertIn("No path from Sat001 to Sat004.", output)

            commands = "5\n1\n4\n6\n"
            below = self.assert_success(run_cli(*args, "--max-distance", "2000.2", input_text=commands))
            self.assertIn("Maximum link distance: 2000.2 km", below)
            self.assertIn("Links: 3", below)
            self.assertIn("No path from Sat001 to Sat004.", below)

            exact = self.assert_success(run_cli(*args, "--max-distance", "2000.25", input_text=commands))
            self.assertIn("Maximum link distance: 2000.25 km", exact)
            self.assertIn("Links: 4", exact)
            self.assertIn("Shortest distance from Sat001 to Sat004: 4000.250 km", exact)
            self.assertIn("Shortest path: Sat001 -> Sat003 -> Sat004", exact)

            zero = self.assert_success(run_cli(*args, "--max-distance", "0", input_text="3\n1\n6\n"))
            self.assertIn("Maximum link distance: 0 km", zero)
            self.assertIn("Links: 1", zero)
            self.assertIn("Direct neighbors: 1", zero)
            self.assertRegex(zero, r"(?m)\bSat001 -> Sat002 +0\.000 km$")


if __name__ == "__main__":
    unittest.main()

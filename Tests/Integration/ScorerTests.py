"""Generated-note tests only. Temporary permission metadata is deliberately fake;
it exercises validation branches and is never evidence of real vocal consent.
"""
import contextlib
import io
import json
from pathlib import Path
import random
import sys
import tempfile
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "Tools"))
import evaluate_notes as scorer


def note(pitch=60, start=0, end=1, identity="1", ambiguous=False):
    return scorer.Note(identity, start, end, pitch, ambiguous)


def oracle_size(reference, prediction, offset=False):
    """Independent exhaustive assignment oracle for small randomized graphs."""
    def visit(index, used):
        if index == len(prediction):
            return 0
        predicted = prediction[index]
        best = visit(index + 1, used)
        for r, expected in enumerate(reference):
            if r in used or expected.midi != predicted.midi or abs(expected.start-predicted.start) > .05 + 1e-12:
                continue
            if offset and abs(expected.end-predicted.end) > max(.05, .2*(expected.end-expected.start)) + 1e-12:
                continue
            best = max(best, 1 + visit(index + 1, used | {r}))
        return best
    return visit(0, set())


class MatchingTests(unittest.TestCase):
    def test_augmenting_path_avoids_greedy_under_count(self):
        reference = [note(start=0, end=.02), note(start=.04, identity="2")]
        prediction = [note(start=.03, end=.035), note(start=.08, identity="2")]
        matches = scorer.maximum_matching(reference, prediction)
        self.assertEqual(len(matches), 2)
        self.assertEqual(len({r for r, _ in matches}), 2)
        self.assertEqual(len({p for _, p in matches}), 2)
        self.assertEqual(matches, scorer.maximum_matching(reference, prediction))

    def test_independent_brute_force_oracle(self):
        rng = random.Random(4671)
        for _ in range(100):
            reference = [note(rng.choice((60, 61)), rng.randrange(6)*.02, .5+rng.randrange(3)*.1, str(i)) for i in range(rng.randrange(6))]
            prediction = [note(rng.choice((60, 61)), rng.randrange(6)*.02, .5+rng.randrange(3)*.1, str(i)) for i in range(rng.randrange(6))]
            for offset in (False, True):
                matches = scorer.maximum_matching(reference, prediction, with_offset=offset)
                self.assertEqual(len(matches), oracle_size(reference, prediction, offset))
                self.assertEqual(len(matches), len({r for r, _ in matches}))
                self.assertEqual(len(matches), len({p for _, p in matches}))

    def test_exact_pitch_and_inclusive_tolerances(self):
        reference = [note(end=2)]
        self.assertEqual(scorer.maximum_matching(reference, [note(start=.05, end=2.4)], with_offset=True), [(0, 0)])
        self.assertFalse(scorer.maximum_matching(reference, [note(start=.050001)]))
        self.assertFalse(scorer.maximum_matching(reference, [note(61)]))
        self.assertFalse(scorer.maximum_matching(reference, [note(end=2.400001)], with_offset=True))
        self.assertEqual(scorer.maximum_matching([note(end=.1)], [note(end=.15)], with_offset=True), [(0, 0)])

    def test_offset_matching_is_recomputed_not_filtered(self):
        reference = [note(end=.02), note(start=.04, identity="2")]
        prediction = [note(start=.03, end=.035), note(start=.049, identity="2")]
        primary = scorer.maximum_matching(reference, prediction)
        filtered = [(r, p) for r, p in primary if abs(reference[r].end-prediction[p].end) <= max(.05, .2*(reference[r].end-reference[r].start))]
        self.assertLess(len(filtered), 2)
        self.assertEqual(len(scorer.maximum_matching(reference, prediction, with_offset=True)), 2)

    def test_duplicates_empty_and_octave_diagnostics(self):
        result = scorer.score_notes([note(ambiguous=True)], [note(), note(identity="2")])
        self.assertEqual(result["matched"], 1)
        self.assertEqual(result["matched_ambiguous_notes"], 1)
        for pitch in (48, 72, 84):
            result = scorer.score_notes([note()], [note(pitch)])
            self.assertEqual(result["matched"], 0)
            self.assertEqual(result["octave_substitutions"], 1)
        self.assertIsNone(scorer.rates(0, 0, 0)["f1"])
        self.assertEqual(scorer.rates(0, 1, 0)["f1"], 0)

    def test_split_merge_are_separate_diagnostics(self):
        split = scorer.score_notes([note()], [note(end=.4), note(start=.6, identity="2")])
        merge = scorer.score_notes([note(end=.4), note(start=.6, identity="2")], [note()])
        self.assertEqual((split["matched"], split["matched_with_offset"], split["split_candidates"]), (1, 0, 1))
        self.assertEqual((merge["matched"], merge["matched_with_offset"], merge["merge_candidates"]), (1, 0, 1))

    def test_candidate_backpressure(self):
        with patch.object(scorer, "MAX_EDGES", 2), self.assertRaises(scorer.EvaluationError):
            scorer.maximum_matching([note(), note(identity="2")], [note(), note(identity="2")])


class ManifestTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory(prefix="voice-midi-generated-score-test-")
        self.root = Path(self.temp.name)
        self.manifest = {"schema_version": 1, "dataset_kind": "synthetic", "prediction_stage": "raw",
                         "held_out_untouched": True, "phrases": []}
        self.path = self.root / "manifest.json"

    def tearDown(self):
        self.temp.cleanup()

    def add_phrase(self, index=0, singer="s01", split="development", rows=None):
        phrase = f"p{index:03}"
        header = "id,start_seconds,end_seconds,midi,ambiguous\n"
        rows = rows if rows is not None else "1,0,.4,60,false\n2,.5,.9,62,false\n3,1,1.4,64,false\n4,1.5,1.9,65,false\n"
        for suffix in ("ref", "pred"):
            (self.root / f"{phrase}-{suffix}.csv").write_text(header + rows)
        (self.root / "test-only-permission.txt").write_text("TEST METADATA ONLY. No real recording or consent.\n")
        self.manifest["phrases"].append({"id": phrase, "singer_id": singer, "split": split, "condition": "clean",
                                         "tags": sorted(scorer.TAGS), "reference": f"{phrase}-ref.csv", "prediction": f"{phrase}-pred.csv",
                                         "permission": {"confirmed": True, "record": "test-only-permission.txt", "redistribution_allowed": False},
                                         "annotation": {"reviewers": ["reviewer_a", "reviewer_b"], "adjudicated": True}})

    def evaluate(self):
        self.path.write_text(json.dumps(self.manifest))
        return scorer.evaluate(self.path)

    def full_manifest(self):
        for i in range(30):
            singer = i // 6
            self.add_phrase(i, f"s{singer:02}", "held_out" if singer == 4 else "development")

    def test_full_synthetic_manifest_never_satisfies_vocal_review(self):
        self.full_manifest()
        report = self.evaluate()
        self.assertEqual(report["overall"]["pitch_onset"]["f1"], 1)
        self.assertEqual(report["held_out_clean"]["phrases"], 6)
        self.assertEqual(len(report["by_singer"]), 5)
        self.assertFalse(report["review"]["eligible_for_vocal_acceptance_review"])
        self.assertNotIn(str(self.root), json.dumps(report))

    def test_structural_vocal_branch_with_fake_test_metadata(self):
        self.full_manifest()
        self.manifest["dataset_kind"] = "permissioned_vocal"
        report = self.evaluate()
        self.assertTrue(report["review"]["eligible_for_vocal_acceptance_review"])
        self.assertTrue(report["review"]["metadata_is_user_attested"])
        self.manifest["phrases"][0]["split"] = "held_out"
        self.assertFalse(self.evaluate()["review"]["protocol_checks_passed"])

    def test_missing_permission_is_rejected_before_scoring(self):
        self.add_phrase(); self.manifest["dataset_kind"] = "permissioned_vocal"
        self.manifest["phrases"][0]["permission"]["confirmed"] = False
        with self.assertRaises(scorer.EvaluationError): self.evaluate()
        self.manifest["phrases"][0]["permission"]["confirmed"] = True
        (self.root / "test-only-permission.txt").unlink()
        with self.assertRaises(scorer.EvaluationError): self.evaluate()

    def test_reviewer_holdout_and_raw_requirements(self):
        self.full_manifest(); self.manifest["dataset_kind"] = "permissioned_vocal"
        self.manifest["phrases"][0]["annotation"]["reviewers"] = ["same", "same"]
        self.manifest["held_out_untouched"] = False
        self.assertFalse(self.evaluate()["review"]["protocol_checks_passed"])
        self.manifest["prediction_stage"] = "scale_fitted"
        with self.assertRaises(scorer.EvaluationError): self.evaluate()

    def test_reused_prediction_and_empty_controls_cannot_inflate_corpus(self):
        self.full_manifest(); self.manifest["dataset_kind"] = "permissioned_vocal"
        self.manifest["phrases"][1]["prediction"] = self.manifest["phrases"][0]["prediction"]
        self.assertFalse(self.evaluate()["review"]["protocol_checks_passed"])
        for row in self.manifest["phrases"]:
            for key in ("reference", "prediction"):
                (self.root / row[key]).write_text("start_seconds,end_seconds,midi\n")
        report = self.evaluate()
        self.assertEqual(report["review"]["nonempty_protocol_phrases"], 0)
        self.assertIsNone(report["clean"]["pitch_onset"]["f1"])
        self.assertFalse(report["review"]["eligible_for_vocal_acceptance_review"])

    def test_bad_csv_and_bounded_input(self):
        self.add_phrase()
        for rows in ("1,nan,1,60,false\n", "1,0,inf,60,false\n", "1,0,1,128,false\n",
                     "1,0,1,60,false\n1,1,2,62,false\n", "1,0,1,60,false\n2,.5,2,62,false\n"):
            (self.root / "p000-ref.csv").write_text("id,start_seconds,end_seconds,midi,ambiguous\n"+rows)
            with self.assertRaises(scorer.EvaluationError): self.evaluate()
        (self.root / "p000-ref.csv").write_bytes(b"x" * (scorer.MAX_FILE_BYTES + 1))
        with self.assertRaises(scorer.EvaluationError): self.evaluate()

    def test_micro_metrics_and_challenging_subset(self):
        self.add_phrase(0)
        self.add_phrase(1, "s02", "held_out", rows="1,0,1,60,true\n")
        self.manifest["phrases"][1]["condition"] = "challenging"
        (self.root / "p001-pred.csv").write_text("start_seconds,end_seconds,midi\n")
        report = self.evaluate()
        self.assertAlmostEqual(report["overall"]["pitch_onset"]["f1"], 8/9)
        self.assertEqual(report["clean"]["pitch_onset"]["f1"], 1)
        self.assertEqual(report["challenging"]["pitch_onset"]["f1"], 0)
        self.assertEqual(report["overall"]["ambiguous_reference_notes"], 1)

    def test_cli_preserves_inputs_and_prior_report_on_failure(self):
        self.add_phrase(); self.evaluate()
        before = self.path.read_bytes()
        with patch.object(sys, "argv", ["scorer", str(self.path), "--output", str(self.path)]), contextlib.redirect_stderr(io.StringIO()):
            self.assertEqual(scorer.main(), 2)
        self.assertEqual(self.path.read_bytes(), before)
        destination = self.root / "report.json"; destination.write_text("previous report")
        with patch.object(sys, "argv", ["scorer", str(self.path), "--output", str(destination)]), patch.object(scorer.os, "replace", side_effect=OSError("disk full")), contextlib.redirect_stderr(io.StringIO()):
            self.assertEqual(scorer.main(), 2)
        self.assertEqual(destination.read_text(), "previous report")
        self.assertFalse(list(self.root.glob(".voice-midi-score-*")))


if __name__ == "__main__":
    unittest.main()

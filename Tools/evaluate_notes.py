"""Offline note evaluation. Standard library only; never loaded by the plugin."""
from __future__ import annotations

import argparse
from collections import deque
import csv
from dataclasses import dataclass
import hashlib
import io
import json
import math
import os
from pathlib import Path
import re
import statistics
import sys
import tempfile

ONSET_TOLERANCE = 0.050
OFFSET_FLOOR = 0.050
OFFSET_FRACTION = 0.20
EPSILON = 1e-12  # Numerical boundary tolerance, not an extra musical allowance.
MAX_NOTES = 4096
MAX_PHRASES = 1000
MAX_FILE_BYTES = 2 * 1024 * 1024
MAX_EDGES = 1_000_000
IDENTIFIER = re.compile(r"[A-Za-z0-9_-]{1,64}\Z")
TAGS = {"hum", "vowel", "syllables", "low_register", "mid_register",
        "high_register", "repeated_notes", "leaps", "dynamics"}


class EvaluationError(ValueError):
    pass


@dataclass(frozen=True)
class Note:
    id: str
    start: float
    end: float
    midi: int
    ambiguous: bool = False


def bounded_bytes(path: Path, label: str) -> bytes:
    try:
        with path.open("rb") as stream:
            data = stream.read(MAX_FILE_BYTES + 1)
    except (OSError, ValueError) as error:
        raise EvaluationError(f"Cannot read {label}") from error
    if len(data) > MAX_FILE_BYTES:
        raise EvaluationError(f"{label} exceeds the 2 MiB input limit")
    return data


def identifier(value, label: str) -> str:
    if not isinstance(value, str) or not IDENTIFIER.fullmatch(value):
        raise EvaluationError(f"{label} must be a 1–64 character pseudonymous identifier")
    return value


def read_notes(path: Path, label: str) -> tuple[list[Note], str]:
    data = bounded_bytes(path, label)
    try:
        reader = csv.DictReader(io.StringIO(data.decode("utf-8-sig")))
        fields = reader.fieldnames or []
        if not {"start_seconds", "end_seconds", "midi"}.issubset(fields) or len(set(fields)) != len(fields):
            raise EvaluationError(f"{label} needs start_seconds,end_seconds,midi columns")
        notes, ids = [], set()
        for row in reader:
            if None in row:
                raise EvaluationError(f"{label} has extra CSV cells without column names")
            if len(notes) >= MAX_NOTES:
                raise EvaluationError(f"{label} exceeds 4096 notes")
            note_id = identifier(row.get("id", str(len(notes) + 1)), f"{label} note ID")
            start, end = float(row["start_seconds"]), float(row["end_seconds"])
            pitch_text = row["midi"]
            if not re.fullmatch(r"[0-9]{1,3}", pitch_text or ""):
                raise EvaluationError(f"{label} MIDI pitches must be integers")
            pitch = int(pitch_text)
            ambiguous = row.get("ambiguous", "").strip().lower()
            if ambiguous not in ("", "0", "1", "false", "true"):
                raise EvaluationError(f"{label} ambiguous must be true/false or 1/0")
            if (note_id in ids or not 0 <= pitch <= 127 or not math.isfinite(start)
                    or not math.isfinite(end) or not 0 <= start < end <= 120):
                raise EvaluationError(f"{label} has duplicate IDs or invalid pitch/time bounds")
            ids.add(note_id)
            notes.append(Note(note_id, start, end, pitch, ambiguous in ("1", "true")))
    except (UnicodeError, csv.Error, TypeError, ValueError, KeyError) as error:
        if isinstance(error, EvaluationError):
            raise
        raise EvaluationError(f"Invalid CSV values in {label}") from error
    notes.sort(key=lambda n: (n.start, n.end, n.midi, n.id))
    if any(a.end > b.start + EPSILON for a, b in zip(notes, notes[1:])):
        raise EvaluationError(f"{label} must be a monophonic non-overlapping stream")
    return notes, hashlib.sha256(data).hexdigest()


def maximum_matching(reference: list[Note], prediction: list[Note], *,
                     with_offset: bool = False, octave: bool = False) -> list[tuple[int, int]]:
    """Deterministic augmenting paths; maximum cardinality, no recursion.

    Return (reference index, prediction index). Stable candidate ordering makes
    ambiguous match choices reproducible; it does not minimize global error.
    """
    adjacent, edges = [], 0
    for predicted in prediction:
        candidates = []
        for index, expected in enumerate(reference):
            distance = abs(predicted.midi - expected.midi)
            pitch_ok = (distance > 0 and distance % 12 == 0) if octave else distance == 0
            if not pitch_ok or abs(predicted.start - expected.start) > ONSET_TOLERANCE + EPSILON:
                continue
            limit = max(OFFSET_FLOOR, OFFSET_FRACTION * (expected.end - expected.start))
            if with_offset and abs(predicted.end - expected.end) > limit + EPSILON:
                continue
            candidates.append(index)
        candidates.sort(key=lambda r: (abs(predicted.start - reference[r].start),
                                       abs(predicted.end - reference[r].end), r))
        edges += len(candidates)
        if edges > MAX_EDGES:
            raise EvaluationError("Too many ambiguous candidate matches; inspect annotation timing")
        adjacent.append(candidates)
    matched_ref: list[int | None] = [None] * len(reference)
    matched_pred: list[int | None] = [None] * len(prediction)
    for root in range(len(prediction)):
        queue, visited = deque([root]), {root}
        parents = {}
        free = None
        while queue and free is None:
            p = queue.popleft()
            for r in adjacent[p]:
                if r in parents:
                    continue
                parents[r] = p
                other = matched_ref[r]
                if other is None:
                    free = r
                    break
                if other not in visited:
                    visited.add(other)
                    queue.append(other)
        while free is not None:
            p = parents[free]
            previous = matched_pred[p]
            matched_ref[free], matched_pred[p] = p, free
            free = previous
    return [(r, p) for r, p in enumerate(matched_ref) if p is not None]


def score_notes(reference: list[Note], prediction: list[Note]) -> dict:
    pairs = maximum_matching(reference, prediction)
    offset_pairs = maximum_matching(reference, prediction, with_offset=True)
    matched_r, matched_p = {r for r, _ in pairs}, {p for _, p in pairs}
    remaining_r = [n for i, n in enumerate(reference) if i not in matched_r]
    remaining_p = [n for i, n in enumerate(prediction) if i not in matched_p]
    octave_pairs = maximum_matching(remaining_r, remaining_p, octave=True)
    overlaps = [[p for p, predicted in enumerate(prediction)
                 if expected.midi == predicted.midi
                 and min(expected.end, predicted.end) - max(expected.start, predicted.start) > EPSILON]
                for expected in reference]
    return {
        "reference_notes": len(reference), "predicted_notes": len(prediction),
        "matched": len(pairs), "matched_with_offset": len(offset_pairs),
        "onset_errors": [abs(reference[r].start - prediction[p].start) for r, p in pairs],
        "ambiguous_reference_notes": sum(n.ambiguous for n in reference),
        "matched_ambiguous_notes": sum(reference[r].ambiguous for r, _ in pairs),
        "octave_substitutions": len(octave_pairs),
        "octave_related_false_positives": sum(any(n.midi != r.midi and (n.midi-r.midi) % 12 == 0 and abs(n.start-r.start) <= ONSET_TOLERANCE+EPSILON for r in reference) for n in remaining_p),
        "split_candidates": sum(len(ps) > 1 for ps in overlaps),
        "merge_candidates": sum(sum(p in ps for ps in overlaps) > 1 for p in range(len(prediction))),
    }


def rates(tp: int, reference: int, prediction: int) -> dict:
    return {"true_positives": tp, "false_positives": prediction - tp,
            "false_negatives": reference - tp,
            "precision": tp / prediction if prediction else None,
            "recall": tp / reference if reference else None,
            "f1": 2 * tp / (reference + prediction) if reference + prediction else None}


def summarize(phrases: list[dict]) -> dict:
    scores = [p["_score"] for p in phrases]
    total = lambda key: sum(s[key] for s in scores)
    errors = [error for score in scores for error in score["onset_errors"]]
    reference, prediction = total("reference_notes"), total("predicted_notes")
    result = {"phrases": len(phrases), "reference_notes": reference, "predicted_notes": prediction,
              "pitch_onset": rates(total("matched"), reference, prediction),
              "pitch_onset_offset": rates(total("matched_with_offset"), reference, prediction),
              "median_onset_absolute_error_seconds": statistics.median(errors) if errors else None}
    for key in ("ambiguous_reference_notes", "matched_ambiguous_notes", "octave_substitutions",
                "octave_related_false_positives", "split_candidates", "merge_candidates"):
        result[key] = total(key)
    result["octave_substitution_rate_per_reference"] = total("octave_substitutions") / reference if reference else None
    return result


def targets_met(summary: dict) -> bool:
    f1 = summary["pitch_onset"]["f1"]
    median = summary["median_onset_absolute_error_seconds"]
    return f1 is not None and median is not None and f1 >= .85 and median <= .030 + EPSILON


def local_path(root: Path, value, label: str) -> Path:
    if not isinstance(value, str) or not value or len(value) > 4096 or "\0" in value:
        raise EvaluationError(f"{label} needs a valid local path")
    return root / value


def evaluate(manifest_path: Path, protected_inputs: set[Path] | None = None) -> dict:
    protected_inputs = set() if protected_inputs is None else protected_inputs
    protected_inputs.add(manifest_path.resolve())
    data = bounded_bytes(manifest_path, "manifest")
    try:
        manifest = json.loads(data)
    except (ValueError, UnicodeError, RecursionError) as error:
        raise EvaluationError("Invalid manifest JSON") from error
    if not isinstance(manifest, dict) or type(manifest.get("schema_version")) is not int or manifest["schema_version"] != 1:
        raise EvaluationError("Expected manifest schema_version 1")
    kind = manifest.get("dataset_kind")
    if kind not in ("synthetic", "permissioned_vocal"):
        raise EvaluationError("dataset_kind must be synthetic or permissioned_vocal")
    if manifest.get("prediction_stage") != "raw":
        raise EvaluationError("Evaluate raw transcription before edits, scale fit or quantization")
    rows = manifest.get("phrases")
    if not isinstance(rows, list) or not 1 <= len(rows) <= MAX_PHRASES:
        raise EvaluationError("Manifest needs 1–1000 phrases")
    root, phrases, seen = manifest_path.parent, [], set()
    prediction_paths = set()
    protocol_issues = []
    for row in rows:
        if not isinstance(row, dict):
            raise EvaluationError("Phrase entries must be objects")
        phrase_id = identifier(row.get("id"), "Phrase ID")
        singer = identifier(row.get("singer_id"), f"{phrase_id} singer ID")
        if phrase_id in seen:
            raise EvaluationError("Duplicate phrase ID")
        seen.add(phrase_id)
        split, condition = row.get("split"), row.get("condition")
        if split not in ("development", "held_out") or condition not in ("clean", "challenging"):
            raise EvaluationError(f"{phrase_id} needs development/held_out and clean/challenging labels")
        tags = row.get("tags", [])
        if not isinstance(tags, list) or any(not isinstance(t, str) or t not in TAGS for t in tags) or len(set(tags)) != len(tags):
            raise EvaluationError(f"{phrase_id} has invalid/duplicate diagnostic tags")
        reference_path = local_path(root, row.get("reference"), f"{phrase_id} reference")
        prediction_path = local_path(root, row.get("prediction"), f"{phrase_id} prediction")
        protected_inputs.update((reference_path.resolve(), prediction_path.resolve()))
        if kind == "permissioned_vocal" and prediction_path.resolve() in prediction_paths:
            protocol_issues.append(f"{phrase_id}: prediction file reused for multiple vocal phrases")
        prediction_paths.add(prediction_path.resolve())
        if kind == "permissioned_vocal":
            permission = row.get("permission", {})
            if (not isinstance(permission, dict) or permission.get("confirmed") is not True
                    or type(permission.get("redistribution_allowed")) is not bool
                    or not isinstance(permission.get("record"), str) or not permission["record"]):
                raise EvaluationError(f"{phrase_id} requires confirmed usage rights and a local record")
            record = local_path(root, permission["record"], f"{phrase_id} permission record")
            protected_inputs.add(record.resolve())
            if not record.is_file():
                raise EvaluationError(f"{phrase_id} permission record is missing")
        annotation = row.get("annotation", {})
        if not isinstance(annotation, dict):
            raise EvaluationError(f"{phrase_id} annotation must be an object")
        reviewers = annotation.get("reviewers", [])
        if (not isinstance(reviewers, list) or len(reviewers) != 2 or any(not isinstance(x, str) or not IDENTIFIER.fullmatch(x) for x in reviewers)
                or len(set(reviewers)) != 2 or annotation.get("adjudicated") is not True):
            protocol_issues.append(f"{phrase_id}: two independent reviewers and adjudication not documented")
        reference, ref_hash = read_notes(reference_path, f"{phrase_id} reference")
        prediction, pred_hash = read_notes(prediction_path, f"{phrase_id} prediction")
        phrases.append({"id": phrase_id, "singer_id": singer, "split": split, "condition": condition,
                        "tags": tags, "reference_sha256": ref_hash, "prediction_sha256": pred_hash,
                        "_score": score_notes(reference, prediction)})
    # Silence/noise controls remain in metrics, but cannot inflate the required
    # number of annotated vocal phrases or the held-out singer/phrase fraction.
    vocal = [p for p in phrases if p["_score"]["reference_notes"] > 0]
    singers = {p["singer_id"] for p in vocal}
    development = {p["singer_id"] for p in vocal if p["split"] == "development"}
    held_out = {p["singer_id"] for p in vocal if p["split"] == "held_out"}
    if kind != "permissioned_vocal":
        protocol_issues.append("Synthetic data cannot satisfy vocal acceptance")
    if len(vocal) < 30 or len(singers) < 5:
        protocol_issues.append("Need at least 30 phrases and five singers")
    if development & held_out:
        protocol_issues.append("Held-out singers overlap development singers")
    if not vocal or 5 * len(held_out) < len(singers) or 5 * sum(p["split"] == "held_out" for p in vocal) < len(vocal):
        protocol_issues.append("Need at least 20% held-out singers and phrases")
    if manifest.get("held_out_untouched") is not True:
        protocol_issues.append("Untouched held-out evaluation is not attested")
    missing_tags = TAGS - {t for p in vocal for t in p["tags"]}
    if missing_tags:
        protocol_issues.append("Missing fixture categories: " + ", ".join(sorted(missing_tags)))
    clean = summarize([p for p in phrases if p["condition"] == "clean"])
    held_clean = summarize([p for p in phrases if p["condition"] == "clean" and p["split"] == "held_out"])
    if not held_clean["reference_notes"]:
        protocol_issues.append("No held-out clean vocal notes to evaluate")
    report = {"schema_version": 1, "dataset_kind": kind, "manifest_sha256": hashlib.sha256(data).hexdigest(),
              "protocol": {"onset_tolerance_seconds": ONSET_TOLERANCE, "offset_floor_seconds": OFFSET_FLOOR,
                           "offset_duration_fraction": OFFSET_FRACTION, "matching": "maximum-cardinality-bfs-v1"},
              "overall": summarize(phrases), "clean": clean,
              "challenging": summarize([p for p in phrases if p["condition"] == "challenging"]),
              "by_split": {split: summarize([p for p in phrases if p["split"] == split]) for split in ("development", "held_out")},
              "held_out_clean": held_clean,
              "by_singer": {s: summarize([p for p in phrases if p["singer_id"] == s]) for s in sorted({p["singer_id"] for p in phrases})},
              "by_tag": {t: summarize([p for p in phrases if t in p["tags"]]) for t in sorted(TAGS)},
              "review": {"protocol_checks_passed": not protocol_issues, "protocol_issues": protocol_issues,
                         "clean_targets_met": targets_met(clean), "held_out_clean_targets_met": targets_met(held_clean),
                         "eligible_for_vocal_acceptance_review": not protocol_issues and targets_met(clean),
                         "metadata_is_user_attested": True,
                         "nonempty_protocol_phrases": len(vocal), "protocol_singer_ids": len(singers),
                         "phrases_outside_4_to_16_note_target": sum(not 4 <= p["_score"]["reference_notes"] <= 16 for p in phrases)},
              "phrases": [{**{k: v for k, v in p.items() if k != "_score"}, "metrics": summarize([p])} for p in phrases]}
    return report


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("manifest", type=Path)
    parser.add_argument("--output", required=True, type=Path, help="Explicit local JSON report destination")
    args = parser.parse_args()
    try:
        protected_inputs: set[Path] = set()
        report = evaluate(args.manifest, protected_inputs)
        if args.output.resolve() in protected_inputs:
            raise EvaluationError("Report destination must not overwrite a manifest, annotation, prediction or permission record")
        # Evaluate fully before replacing any existing report. No audio is read.
        output = json.dumps(report, indent=2, allow_nan=False) + "\n"
        temporary = None
        try:
            with tempfile.NamedTemporaryFile(mode="w", encoding="utf-8", dir=args.output.parent,
                                             prefix=".voice-midi-score-", suffix=".tmp", delete=False) as stream:
                temporary = Path(stream.name)
                stream.write(output)
                stream.flush()
                os.fsync(stream.fileno())
            os.replace(temporary, args.output)
        finally:
            if temporary is not None:
                temporary.unlink(missing_ok=True)
    except (EvaluationError, OSError) as error:
        print(f"Evaluation failed: {error if isinstance(error, EvaluationError) else 'cannot access local input or report destination'}", file=sys.stderr)
        return 2
    print(f"Scored {report['overall']['phrases']} phrases ({report['dataset_kind']}); vocal review eligibility: {report['review']['eligible_for_vocal_acceptance_review']}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

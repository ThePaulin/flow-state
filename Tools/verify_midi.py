"""Independent SMF reader/oracle for deterministic C++ writer fixtures.

Python standard library only; never imported by the plugin. Supports running
status and variable meta/SysEx lengths independently of the writer's event model.
"""
import pathlib
import struct
import sys


def parse(path):
    data = memoryview(path.read_bytes())
    assert bytes(data[:4]) == b'MThd'
    length, kind, count, ppq = struct.unpack_from('>IHHH', data, 4)
    assert length == 6 and kind in (0, 1) and ppq == 960
    assert kind != 0 or count == 1
    pos, tracks = 8 + length, []
    for _ in range(count):
        assert bytes(data[pos:pos+4]) == b'MTrk'
        size = struct.unpack_from('>I', data, pos+4)[0]
        pos += 8
        end, now, running = pos + size, 0, None
        events, active, notes = [], {}, []
        def vlq():
            nonlocal pos
            value = 0
            for _ in range(4):
                assert pos < end
                b = data[pos]
                pos += 1
                value = (value << 7) | (b & 127)
                if not b & 128:
                    return value
            raise AssertionError('oversized VLQ')
        while pos < end:
            now += vlq()
            status = data[pos]
            if status & 128:
                pos += 1
                if status < 240:
                    running = status
            else:
                assert running is not None
                status = running
            if status == 255:
                running = None
                meta = data[pos]
                pos += 1
                n = vlq()
                payload = bytes(data[pos:pos+n])
                pos += n
                events.append((now, 'meta', meta, payload))
                if meta == 47:
                    assert n == 0 and pos == end and not active
            elif status in (240, 247):
                running = None
                n = vlq()
                pos += n
            else:
                code, channel = status & 240, status & 15
                n = 1 if code in (192, 208) else 2
                payload = list(data[pos:pos+n])
                pos += n
                assert all(b < 128 for b in payload)
                if code in (128, 144):
                    pitch, velocity = payload
                    key = (channel, pitch)
                    on = code == 144 and velocity > 0
                    events.append((now, 'on' if on else 'off', channel, pitch))
                    if on:
                        assert key not in active, 'overlapping same-pitch MIDI voice'
                        active[key] = (now, velocity)
                    else:
                        start, vel = active.pop(key)
                        assert now > start
                        notes.append((channel, pitch, start, now, vel))
        assert pos == end and not active
        assert events[-1] == (15360, 'meta', 47, b''), 'intended trailing-rest end marker'
        # Every same-tick note-off precedes note-on, irrespective of channel.
        for tick in {event[0] for event in events}:
            order = [event[1] for event in events if event[0] == tick and event[1] in ('on', 'off')]
            assert order == sorted(order, key=lambda item: item == 'on')
        tracks.append((events, sorted(notes)))
    assert pos == len(data)
    return kind, tracks


def verify(root):
    expected = sorted([(0,60,960,1920,100), (1,64,960,1920,80), (0,60,1920,2880,90), (1,65,1920,2880,70)])
    for name in ('type1', 'type0', 'no-meta', 'minor-3-4'):
        kind, tracks = parse(root / f'{name}.mid')
        notes = sorted(note for _, track_notes in tracks for note in track_notes)
        assert notes == expected, (name, notes)
        meta = [(event[2], event[3]) for events, _ in tracks for event in events if event[1] == 'meta']
        assert ((81, bytes([7,161,32])) in meta) == (name != 'no-meta')
        if name == 'type1':
            assert kind == 1 and len(tracks) == 3
            assert (89, b'\x00\x00') in meta and (88, b'\x04\x02\x18\x08') in meta
            assert (3, b'Melody') in meta and (3, b'Harmony 1') in meta
        if name == 'minor-3-4':
            assert (89, b'\x00\x01') in meta and (88, b'\x03\x02\x18\x08') in meta
        if name == 'no-meta':
            assert all(t not in (81,88,89) for t, _ in meta)
    for name, channel in [('melody', 0), ('generated', 1)]:
        _, tracks = parse(root / f'{name}.mid')
        notes = sorted(note for _, track_notes in tracks for note in track_notes)
        assert notes == [note for note in expected if note[0] == channel]
    _, tracks = parse(root / 'repaired.mid')
    assert sorted(note for _, notes in tracks for note in notes) == [(0,60,120,480,80),(0,60,480,960,90)]
    _, tracks = parse(root / 'empty.mid')
    assert not any(notes for _, notes in tracks)
    third = [(voice, pitch, (i+1)*960, (i+2)*960, 100 if voice == 0 else 80)
             for voice, pitches in enumerate(((60,62,64),(64,65,67))) for i, pitch in enumerate(pitches)]
    triad = [(voice, pitch, (i+1)*960, (i+2)*960, 100 if voice == 0 else 80)
             for voice, pitches in enumerate(((72,74,76),(64,65,67),(55,57,59))) for i, pitch in enumerate(pitches)]
    for name, expected_notes in [('creative-third',third), ('creative-triad',triad),
                                 ('creative-root',[n for n in triad if n[0] == 0]),
                                 ('creative-generated',[n for n in triad if n[0] > 0]),
                                 ('creative-solo',[n for n in triad if n[0] == 1])]:
        _, tracks = parse(root / f'{name}.mid')
        assert sorted(note for _, notes in tracks for note in notes) == sorted(expected_notes), name
    print('Independent SMF parser: 13 files passed, exact notes/metadata/EOT and retrigger order')


if __name__ == '__main__':
    verify(pathlib.Path(sys.argv[1]))

"""Encode the full-frame, short-window VP8L profile used by the AD15 decoder."""

from collections import Counter
from itertools import groupby
from struct import pack

import huff565

WIDTH, HEIGHT = 320, 172
BLOCK_BITS = 4
BLOCK = 1 << BLOCK_BITS
HISTORY = 512
CODE_LENGTH_ORDER = (17, 18, 0, 1, 2, 3, 4, 5, 16, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15)
SCORES = tuple(min(x, 256 - x).bit_length() for x in range(256))
CLIP = tuple(max(0, min(255, x)) for x in range(-255, 511))


class BitWriter:
    def __init__(self):
        self.data = bytearray()
        self.word = self.bits = 0

    def put(self, value, bits):
        self.word |= value << self.bits
        self.bits += bits
        while self.bits >= 8:
            self.data.append(self.word & 255)
            self.word >>= 8
            self.bits -= 8

    def finish(self):
        if self.bits:
            self.data.append(self.word)
        return bytes(self.data)


def canonical_codes(lengths):
    result = {}
    code = previous = 0
    for bits, value in sorted((length, symbol) for symbol, length in enumerate(lengths) if length):
        code <<= bits - previous
        result[value] = (int(f"{code:0{bits}b}"[::-1], 2), bits)
        previous = bits
        code += 1
    return result


def length_tokens(lengths):
    for length, group in groupby(lengths):
        count = sum(1 for _ in group)
        if length:
            yield length, 0, 0
            count -= 1
            while count >= 3:
                run = min(count, 6)
                yield 16, run - 3, 2
                count -= run
        else:
            while count >= 11:
                run = min(count, 138)
                yield 18, run - 11, 7
                count -= run
            if count >= 3:
                yield 17, count - 3, 3
                count = 0
        yield from ((length, 0, 0),) * count


def write_tree(writer, counts, alphabet):
    used = sorted(counts or {0: 1})
    if len(used) <= 2 and used[-1] < 256:
        writer.put(1, 1)
        writer.put(len(used) - 1, 1)
        wide = used[0] > 1
        writer.put(wide, 1)
        writer.put(used[0], 8 if wide else 1)
        if len(used) == 2:
            writer.put(used[1], 8)
            return {used[0]: (0, 1), used[1]: (1, 1)}
        return {used[0]: (0, 0)}

    prefix = [counts[i] for i in range(used[-1] + 1)]
    if len(used) == 1:
        lengths = [int(bool(value)) for value in prefix]
    else:
        lengths = huff565.code_lengths(prefix)
        while max(lengths) > 15:
            prefix = [(value + 1) // 2 for value in prefix]
            lengths = huff565.code_lengths(prefix)

    # The secondary tree encodes literals and runs of unused or equal lengths.
    tokens = list(length_tokens(lengths))
    if len(tokens) < 2 and len(lengths) < alphabet:
        lengths.extend([0] * (alphabet - len(lengths)))
        tokens = list(length_tokens(lengths))
    frequencies = Counter(value for value, _, _ in tokens)
    if len(frequencies) == 1:
        value = next(iter(frequencies))
        meta_lengths = [int(i == value) for i in range(19)]
        meta_codes = {value: (0, 0)}
    else:
        weights = [frequencies[i] for i in range(19)]
        meta_lengths = huff565.code_lengths(weights)
        while max(meta_lengths) > 7:
            weights = [(value + 1) // 2 for value in weights]
            meta_lengths = huff565.code_lengths(weights)
        meta_codes = canonical_codes(meta_lengths)
    last_length = max(4, max(i + 1 for i, symbol in enumerate(CODE_LENGTH_ORDER) if meta_lengths[symbol]))
    writer.put(0, 1)
    writer.put(last_length - 4, 4)
    for value in CODE_LENGTH_ORDER[:last_length]:
        writer.put(meta_lengths[value], 3)
    # This limit counts encoded symbols, including repeats.
    use_limit = len(lengths) != alphabet
    writer.put(use_limit, 1)
    if use_limit:
        bits = max(2, ((len(tokens) - 2).bit_length() + 1) & ~1)
        writer.put((bits - 2) // 2, 3)
        writer.put(len(tokens) - 2, bits)
    for symbol, extra, bits in tokens:
        writer.put(*meta_codes[symbol])
        writer.put(extra, bits)

    return {used[0]: (0, 0)} if len(used) == 1 else canonical_codes(lengths)


def prefix(number):
    if number <= 4:
        return number - 1, 0, 0
    value = number - 1
    high = value.bit_length() - 1
    bits = high - 1
    return (high << 1) | ((value >> bits) & 1), value & ((1 << bits) - 1), bits


def matches(pixels, width):
    recent = {}
    position = 0
    near = {width: 1, 1: 2, width + 1: 3, width - 1: 4, 2: 6, 3: 14, 4: 24}
    while position < len(pixels):
        color = pixels[position]
        best = 1
        distance = 0
        last = recent.get(color, -HISTORY - 1)
        above = position - width
        for previous in (last, above, above - 1, above + 1):
            gap = position - previous
            if previous < 0 or not 0 < gap <= HISTORY or pixels[previous] != color:
                continue
            maximum = min(4096, len(pixels) - position)
            size = 1
            while size < maximum and pixels[position + size] == pixels[previous + size]:
                size += 1
            if size > best:
                best, distance = size, gap
            if best == maximum:
                break
        if distance:
            yield best, near.get(distance, distance + 120)
        else:
            yield color, 0
        for end in range(position, position + best):
            recent[pixels[end]] = end
        position += best


def write_image(writer, pixels, width, alpha, main):
    writer.put(0, 1)  # No color cache.
    if main:
        writer.put(0, 1)  # One set of prefix codes for the main image.

    counts = [Counter() for _ in range(5)]
    counts[3][alpha] = 1
    tokens = []
    for value, distance in matches(pixels, width):
        if distance:
            length_code, length_bits, length_count = prefix(value)
            distance_code, distance_bits, distance_count = prefix(distance)
            counts[0][256 + length_code] += 1
            counts[4][distance_code] += 1
            tokens.append((256 + length_code, length_bits, length_count,
                           distance_code, distance_bits, distance_count))
        else:
            red, green, blue = value >> 16, (value >> 8) & 255, value & 255
            counts[0][green] += 1
            counts[1][red] += 1
            counts[2][blue] += 1
            tokens.append((green, red, blue))
    trees = [write_tree(writer, hist, size) for hist, size in zip(counts, (280, 256, 256, 256, 40))]
    green_code, red_code, blue_code, _, distance_code = trees
    for token in tokens:
        writer.put(*green_code[token[0]])
        if token[0] < 256:
            writer.put(*red_code[token[1]])
            writer.put(*blue_code[token[2]])
        else:
            writer.put(token[1], token[2])
            writer.put(*distance_code[token[3]])
            writer.put(token[4], token[5])


def predictor_candidates(channel):
    size = len(channel)
    left = bytearray(size)
    top = bytearray(size)
    gradient = bytearray(size)
    for i in range(size):
        color = channel[i]
        up = channel[i - WIDTH] if i >= WIDTH else 0
        if i % WIDTH == 0:
            a = b = c = up
        elif i < WIDTH:
            a = b = c = channel[i - 1]
        else:
            a = channel[i - 1]
            b = up
            c = CLIP[255 + a + b - channel[i - WIDTH - 1]]
        left[i] = (color - a) & 255
        top[i] = (color - b) & 255
        gradient[i] = (color - c) & 255
    return left, top, gradient


def predict(image):
    channels = [predictor_candidates(channel.tobytes()) for channel in image.split()]
    scores = [candidate.translate(bytes(SCORES)) for channel in channels for candidate in channel]
    modes = []
    residuals = [bytearray(WIDTH * HEIGHT) for _ in range(3)]
    for y in range(0, HEIGHT, BLOCK):
        for x in range(0, WIDTH, BLOCK):
            ranges = [(k * WIDTH + x, k * WIDTH + x + BLOCK)
                      for k in range(y, min(HEIGHT, y + BLOCK))]
            cost = [sum(sum(score[begin:end]) for score in scores[mode::3] for begin, end in ranges)
                    for mode in range(3)]
            best = min(range(3), key=cost.__getitem__)
            modes.append((1, 2, 12)[best] << 8)
            for output, channel in zip(residuals, channels):
                candidate = channel[best]
                for begin, end in ranges:
                    output[begin:end] = candidate[begin:end]
    red, green, blue = residuals
    return modes, [(r << 16) | (g << 8) | b for r, g, b in zip(red, green, blue)]


def encode(image):
    if image.mode != "RGB" or image.size != (WIDTH, HEIGHT):
        raise ValueError("Expected an opaque 320x172 RGB image")
    modes, residuals = predict(image)
    writer = BitWriter()
    writer.put(WIDTH - 1, 14)
    writer.put(HEIGHT - 1, 14)
    writer.put(0, 4)  # Opaque, version zero.
    writer.put(1, 1)
    writer.put(0, 2)  # VP8L predictor transform.
    writer.put(BLOCK_BITS - 2, 3)
    write_image(writer, modes, WIDTH // BLOCK, alpha=255, main=False)
    writer.put(0, 1)  # No additional transforms.
    write_image(writer, residuals, WIDTH, alpha=0, main=True)
    return b"\x2f" + writer.finish()


def container(payload):
    padded = payload + bytes(len(payload) % 2)
    return b"RIFF" + pack("<I", 12 + len(padded)) + b"WEBPVP8L" + pack("<I", len(payload)) + padded

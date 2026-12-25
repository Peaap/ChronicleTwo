"""Token helpers for the native timing manifest."""
import re

TOKEN = re.compile(r'\w+|>>=|<<=|->\*|\.\.\.|::|->|\+\+|--|&&|\|\||[+*/%&|^!=<>-]=|<<|>>|.')

def literal_end(text, start):
    """Skip comments and C++ literals, including escaped and raw strings."""
    if text.startswith("//", start):
        end = text.find("\n", start + 2)
        return len(text) if end < 0 else end
    if text.startswith("/*", start):
        end = text.find("*/", start + 2)
        if end < 0:
            raise ValueError("unterminated comment")
        return end + 2
    for prefix in ('R"', 'u8R"', 'uR"', 'UR"', 'LR"'):
        if not text.startswith(prefix, start):
            continue
        delimiter_start = start + len(prefix)
        opening = text.find("(", delimiter_start)
        if opening < 0 or opening - delimiter_start > 16:
            raise ValueError("invalid raw string")
        delimiter = text[delimiter_start:opening]
        closing = ")" + delimiter + '"'
        end = text.find(closing, opening + 1)
        if end < 0:
            raise ValueError("unterminated raw string")
        return end + len(closing)
    if text[start] in "\"'":
        quote = text[start]
        index = start + 1
        while index < len(text):
            if text[index] == "\\":
                index += 2
            elif text[index] == quote:
                return index + 1
            else:
                index += 1
        raise ValueError("unterminated literal")
    return start


def arguments(text, opening):
    stack = [")"]
    comma = None
    index = opening + 1
    pairs = {"(": ")", "[": "]", "{": "}"}
    while index < len(text):
        end = literal_end(text, index)
        if end != index:
            index = end
            continue
        char = text[index]
        if char in pairs:
            stack.append(pairs[char])
        elif char in ")]}":
            if char != stack.pop():
                raise ValueError("unbalanced PAL_TIMING argument")
            if not stack:
                if comma is None:
                    raise ValueError("PAL_TIMING requires two arguments")
                if not text[comma + 1:index].strip():
                    raise ValueError("empty NTSC argument")
                pal = text[opening + 1:comma].strip()
                if not pal:
                    raise ValueError("empty PAL argument")
                return pal, text[comma + 1:index].strip(), index + 1
        elif char == "," and len(stack) == 1:
            if comma is not None:
                raise ValueError("PAL_TIMING requires exactly two arguments")
            comma = index
        index += 1
    raise ValueError("unterminated PAL_TIMING")


def token_lines(text):
    """Ignore spacing between tokens, preserving spacing inside literals/comments."""
    result = [[]]
    index = 0
    while index < len(text):
        end = literal_end(text, index)
        if end != index:
            parts = text[index:end].split("\n")
            result[-1].append(parts[0])
            for part in parts[1:]:
                result.append([part])
        elif text[index].isspace():
            end = index + 1
            if text[index] == "\n":
                result.append([])
        else:
            token = TOKEN.match(text, index)
            end = index + len(token.group())
            result[-1].append(text[index:end])
        index = end
    return [tuple(line) for line in result]


def tokens(text):
    return tuple(token for line in token_lines(text) for token in line)

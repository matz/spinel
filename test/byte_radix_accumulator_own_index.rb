# spinel: int64
# A program's own Array#[] or String#ord may return more than a byte, so
# `s.bytes[i]` and `"a".ord` added in a short literal-bound loop grow the
# accumulator into a Bignum as Ruby's Integer does
class Array
  def [](i) = 1152921504606846976
end
class String
  def ord = 1152921504606846976
end

def via_index(s)
  n = 0; i = 0
  while i < 2; n = n * 256 + s.bytes[i]; i += 1; end
  n
end

def via_ord
  n = 0; i = 0
  while i < 2; n = n * 256 + "a".ord; i += 1; end
  n
end

p via_index("ab"), via_ord

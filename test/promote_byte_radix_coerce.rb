# spinel: int64
# A boxed step operand that is a program object answers `|` through its
# coerce on the Bignum the accumulator grows into, as on a machine Integer
class Ten
  def coerce(other) = [other, 10]
end

def grow(b, passes)
  n = 1
  i = 0
  while i < passes
    n = (n << 8) | b
    i += 1
  end
  n
end

p grow([Ten.new, 1][0], 9), grow([7, 1][0], 9)

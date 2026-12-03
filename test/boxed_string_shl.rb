# spinel: int64
# Boxed String#<< checks frozen before inspecting/converting the operand,
# converts non-String/non-Integer operands via #to_str, and rejects
# out-of-range Bignums with RangeError.

class StrLike
  def to_str
    puts :converted
    "tag"
  end
end

class BadToStr
  def to_str
    puts :bad_converted
    nil
  end
end

class FreezeInToStr
  def initialize(target) = @target = target
  def to_str
    @target.freeze
    "late"
  end
end

def try_shl(s, x)
  d = [s, 1][0]
  d << x
  p d
rescue => e
  p [e.class.name, d]
end

# Out-of-range Bignum raises RangeError (not truncated codepoint)
try_shl(String.new("seed"), 2**65)
try_shl(String.new("seed"), -(2**65))

# Frozen String raises FrozenError before checking/converting operand
try_shl("frozen".freeze, -1)
try_shl("frozen".freeze, 2**65)
try_shl("frozen".freeze, Object.new)
try_shl("frozen".freeze, StrLike.new)

class TextArray < Array
  def to_str = "ary_tag"
end

# Mutable String converts operand via #to_str, or raises TypeError
try_shl(String.new("seed"), StrLike.new)
try_shl(String.new("seed"), TextArray.new)
try_shl(String.new("seed"), BadToStr.new)
try_shl(String.new("seed"), Object.new)
try_shl(String.new("seed"), Object)
try_shl(String.new("seed"), Encoding::UTF_8)

# Receiver frozen during #to_str still raises FrozenError
s = String.new("live")
try_shl(s, FreezeInToStr.new(s))

# Integer codepoint and self-append still work in place
m = String.new("a")
d = [m, 1][0]
d << 66
d << d
p [m, d, m.equal?(d)]

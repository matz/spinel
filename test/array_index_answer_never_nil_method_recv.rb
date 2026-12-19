# A bit operation whose receiver is the answer of a method of the
# program's, every value of which is never nil (`@s0 = Rng.mix32(...)`,
# then `@s0 | @s1`), cannot meet a typed Array's index answer that is
# nil, so it leaves that answer an Integer that may be nil
# (an_int_nil_sensitive_use). Before, it boxed every index query of the
# program, and --strict-rbs refused role_index.
class Rng
  MASK32 = 0xFFFFFFFF
  # @rbs @s0: Integer
  # @rbs @s1: Integer

  #: (Integer seed) -> void
  def initialize(seed)
    @s0 = Rng.mix32(seed & MASK32)
    @s1 = Rng.mix32((seed + 7) & MASK32)
    @s0 = 1 if (@s0 | @s1) == 0
  end

  #: (Integer x) -> Integer
  def self.mix32(x)
    z = ((x ^ (x >> 16)) * 0x21F0AAAD) & MASK32
    (z ^ (z >> 15)) & MASK32
  end

  #: () -> Integer
  def state = @s0 ^ @s1
end

class Names
  # @rbs @roles: Array[String]

  #: (Array[String] roles) -> void
  def initialize(roles)
    @roles = roles
  end

  #: (String role) -> Integer
  def role_index(role)
    @roles.index(role) || -1
  end
end

n = Names.new(["a", "b"])
puts n.role_index("b")
puts n.role_index("z")
puts Rng.new(3).state

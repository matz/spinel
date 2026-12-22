# A method whose last statement is an explicit `return` of a value never
# nil (`return y & 0xFFFF`) answers no nil: a bit operation on its answer
# cannot meet a typed Array's index answer that is nil, so it leaves that
# answer an Integer that may be nil (an_int_nil_sensitive_use). Before,
# it boxed every index query of the program, and --strict-rbs refused
# role_index.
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

class Mix
  #: (Integer x) -> Integer
  def self.m(x)
    y = x + 1
    return y & 0xFFFF
  end
end

n = Names.new(["a", "b"])
puts n.role_index("b")
puts n.role_index("z")
puts(Mix.m(3) | 1)

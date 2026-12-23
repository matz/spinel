# `a.index(v) || -1` in a method declared `-> Integer` under --strict-rbs
# answers unboxed in a program where a bit operation reads an Integer that
# may be nil (`v & 1`, `xs[0]`): the `||` replaces the nil, and every caller
# gets an Integer. (infer-test checks the C.)
class Names
  #: (Array[String] roles) -> void
  def initialize(roles)
    @roles = roles
  end

  #: (String role) -> Integer
  def role_index(role)
    @roles.index(role) || -1
  end

  #: (String role, String other) -> Integer
  def either(role, other)
    @roles.index(role) || @roles.rindex(other) || -2
  end

  #: (String role) -> Integer
  def by_return(role)
    return (@roles.find_index(role) || -3) if role != "b"
    role.empty? ? 0 : @roles.index(role) || -4
  end
end

#: (Integer v) -> void
def low_bit(v)
  puts(v & 1)
end

xs = [5, 6]
low_bit(xs[0])
low_bit(xs[1])
n = Names.new(["a", "b"])
puts n.role_index("b"), n.role_index("z")
puts n.either("a", "b"), n.either("z", "b"), n.either("z", "y")
puts n.by_return("a"), n.by_return("z"), n.by_return("b")

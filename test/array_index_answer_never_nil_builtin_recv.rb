# A bit operation whose receiver is a builtin's Integer answer its row
# never makes nil and that is none of the values the call was handed
# (`ARGV.length | 1`) cannot meet a typed Array's index answer that is
# nil, so it leaves that answer an Integer that may be nil
# (an_int_nil_sensitive_use). Before, it boxed every index query of the
# program, and --strict-rbs refused role_index.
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
puts(ARGV.length | 1)
puts("abc".bytesize & 3)

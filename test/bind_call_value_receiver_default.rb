# Both arms are emitted. The value receiver reads its default through
# the same struct expression that is passed to the method.
class V
  def initialize(x)
    @x = x
  end
  def m(y = @x)
    y
  end
end
p V.new(7).m
class Other
  def initialize
    @x = 42
  end
  def m(y = @x)
    y
  end
end
k = ARGV.empty? ? Other : V
u = k.instance_method(:m)
p u.bind_call(Other.new)

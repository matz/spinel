# K defines no `new` of its own: K.new is Class#new, whose construction is
# made at each call site, so a Method of it has no compiled function to
# bind, and calling one is refused at its line (docs/limitations.md). A
# Method only read (its name, its class) runs nothing and still compiles.
# spinel: reject-unsupported: a Method of a class's `new` that the program does not define
class K
  attr_reader :v
  def initialize(a) = @v = a
end
p K.method(:new).name
p K.method(:new).call(3).v

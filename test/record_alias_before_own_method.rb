# An alias of a Struct's or Data's own method, taken before the class defines
# that method again, keeps the builtin.
S = Struct.new(:x, :y)
class S
  alias old_a to_a
  alias old_v values
  alias old_d deconstruct
  alias old_m members
  alias old_h to_h
  alias old_n size
  alias old_i inspect
  alias get []
  alias set []=
  alias same ==
  def to_a = [:own] + old_a
  def values = [:own] + old_v
  def deconstruct = [:own] + old_d
  def members = [:own] + old_m
  def to_h = old_h.merge(own: 1)
  def size = old_n + 10
  def inspect = "own " + old_i
  def [](k) = "own #{get(k)}"
  def []=(k, v)
    set(k, v + 1)
  end
  def ==(o) = !same(o)
end
s = S.new(1, 2)
p s.to_a, s.values, s.deconstruct, s.members, s.to_h, s.size, s
p s.old_a, s.old_v, s.old_d, s.old_m, s.old_h, s.old_n
puts s.old_i
p s[:x], s.get("y")
s[:x] = 5
p s.get(0), s == S.new(6, 2), s.same(S.new(6, 2))
begin
  s.get(7)
rescue IndexError => e
  puts e.message
end

D = Data.define(:x) do
  alias_method :old_h, :to_h
  alias_method :old_i, :inspect
  def to_h = old_h.merge(own: 1)
  def inspect = "own " + old_i
end
p D.new(1).to_h, D.new(1).old_h, D.new(1)

# the alias under a bare private, a subclass, and values of several classes
class V < Struct.new(:x)
  private
  alias old to_a
  def to_a = [:own] + old
  public :to_a
end
class T < V
  def to_a = [:t] + super
end
p V.public_method_defined?(:old), T.new(4).to_a, T.new(4).old
[V.new(1), T.new(2), [9]].each { |v| p v.to_a }
[V.new(1), T.new(2)].each { |v| p v.old }

# a method the class has already is the one the alias takes
E = Struct.new(:x)
class E
  def to_a = [:first]
  alias old to_a
  def to_a = [:own] + old
end
p E.new(1).to_a, E.new(1).old

# a module prepended after the alias
module M
  def to_a = [:mod] + old
end
F = Struct.new(:x)
class F
  alias old to_a
  prepend M
end
p F.new(1).to_a, F.new(1).old

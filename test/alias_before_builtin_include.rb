# `alias x tally` above `include Enumerable` finds no such method: NameError,
# and no method x. The same of Comparable, by alias_method, in a module, and
# where a module of the program brings Enumerable.
module M; def mm = :mm; end
class E1
  def each = yield(1)
  begin; alias x tally; rescue NameError => e; puts e.message; p e.name; end
  include Enumerable
  alias y tally
end
p E1.new.y, E1.new.respond_to?(:x), E1.new.respond_to?(:y)
class E2
  def <=>(o) = 0
  begin; alias x clamp; rescue NameError => e; puts e.message; end
  include Comparable
  alias y clamp
end
p E2.new.respond_to?(:x), E2.new.respond_to?(:y)
class E3
  begin; alias x mm; rescue NameError => e; puts e.message; end
  include M
  alias y mm
end
p E3.new.y, E3.new.respond_to?(:x)
class E4
  def each = yield(2)
  begin; alias_method :x, :map; rescue NameError => e; puts e.message; end
  include Enumerable
  alias_method :y, :map
end
p E4.new.y { |v| v + 1 }, E4.new.respond_to?(:x)
p((E4.new.x rescue $!.class))
module N; include Enumerable; end
class J1
  def each = yield(1)
  begin; alias x to_a; rescue NameError => e; puts e.message; end
  include N
  alias y to_a
end
p J1.new.y, J1.new.respond_to?(:x)
# one the class has by then
class J2
  include N
  def each = yield(2)
  alias x to_a
end
p J2.new.x
# ...an include in a superclass or an earlier opening counts
class G0; include Enumerable; def each = yield(3); end
class G1 < G0; alias x to_a; end
p G1.new.x
class G2; def each = yield(4); end
class G2; include Enumerable; end
class G2; alias x to_a; end
p G2.new.x
# a method of its own of that name, ahead
class G3
  def each = yield(5)
  def map = :own
  alias x map
  include Enumerable
end
p G3.new.x, G3.new.map
module Q
  begin; alias x to_a; rescue NameError => e; puts e.message; end
  include Enumerable
  alias y to_a
end
class J10; include Q; def each = yield(10); end
p J10.new.y, J10.new.respond_to?(:x)
class J11
  def each = yield(11)
  alias x to_s
  alias k dup
  include Enumerable
end
p J11.new.x.class

# Data#with on an object of a subclass, held in a slot of the class above or as self in its method, copies the object's class.
Tok1 = Data.define(:type, :value) do
  def self.word(s) = new(type: :word, value: s)
  def self.list(a) = a.map { new(:w, _1) }
  def self.none = new(nil, nil)
  def initialize(type:, value: nil) = super(type: type.to_s, value:)
end
class Tk1 < Tok1
  def self.word(s) = super(s.upcase)
  def self.list(a) = super
  def self.none = super
end
p Tk1.word("a"), Tk1.list([1, 2]), Tk1.none, Tok1.word("a"), Tk1.word("a").with(value: 3), Tk1.word("a") == Tk1.word("a"), Tk1.word("A") == Tok1.word("A")
class T2 < Data.define(:a, :b)
  def self.mk(a) = new(a, 1)
  def up = with(b: 5)
  def tt = to_h
end
class U2 < T2
  def self.mk(a) = super
  def up = super
end
class V2 < T2; end
u = U2.mk(1)
p u.with(a: 2), u.up, V2.new(1, 2).up, T2.mk(1).up, u.dup, u.clone, u.to_h, u.hash == U2.new(1, 1).hash, u.inspect, "#{u}"
x = ARGV.empty? ? U2.new(3, 4) : T2.new(1, 2)
p x.with(a: 9), x.with, x.with(**{b: 1}), x.up
case u
in U2(a:) then p [:u, a]
end
case u
in {a:, b:} then p [a, b]
end
p u.is_a?(U2), U2 === u, u.class, u.instance_of?(T2), u.eql?(T2.new(1, 1)), u == T2.new(1, 1)
class W03; end
class T3 < Data.define(:a, :b)
  def self.mk(a) = new(a, 1)
  def up = with(b: 5)
end
class U3 < T3; end
p U3.new(1, 2).with(a: 3), U3.new(1, 2).up, T3.mk(1).up
class I3 < Data.define(:a)
  def initialize(a:) = super(a: a + 1)
  def up = with(a: 5)
  def self.z = 0
end
class K3 < I3; end
class K23 < I3
  def initialize(a:) = super(a: a * 10)
end
p K3.new(a: 1).up, K23.new(a: 1).up, I3.new(a: 1).up
p((K3.new(a: 1).with(z: 1) rescue [$!.class, $!.message]))

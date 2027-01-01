# A class of the program's own below OpenStruct: its members, its own
# methods over them, and what CRuby answers for the class.
require "ostruct"

class Point < OpenStruct
  def sum = x + y
  def x2 = self[:x] * 2
  def merged(other) = self.class.new(to_h.merge(other.to_h))
  def own_table = table
end

a = Point.new(x: 1, y: 2)
p a
puts a, a.sum, a.x2
a.z = [1, { k: "v" }]
p a.z, a[:z], a["z"], a.missing, a[:missing]
a[:x] = 10
a["w"] = nil
p a.sum, a.to_h, a.w
p a.respond_to?(:x), a.respond_to?(:x=), a.respond_to?(:nope), a.respond_to?(:sum), a.respond_to?(:w)
p a.dig(:z, 1, :k), a.dig(:none, 1)
begin
  a.dig(1)
rescue TypeError => e
  puts e.message
end
p a.delete_field(:z), a.delete_field(:zz) { :none }
begin
  a.delete_field(:zz)
rescue NameError => e
  puts e.message, e.name
end
p a.each_pair.to_a
a.each_pair { |k, v| p [k, v] }
p a.to_h { |k, v| [k.to_s, v.to_s] }

b = a.dup
b.x = 0
p a.x, b.x, a == b, a == a.dup, a.eql?(a.dup), a.hash == a.dup.hash
p a == OpenStruct.new(a.to_h), a == a.to_h
p a.merged(OpenStruct.new(q: 1)), a.own_table
p a.table

p Point.superclass, Point.superclass == OpenStruct, Point < OpenStruct, a.is_a?(OpenStruct), OpenStruct === a
p Point.ancestors.first(3)
p a.class, a.instance_of?(OpenStruct), Point.instance_method(:sum).owner

case a
when OpenStruct then puts "an OpenStruct"
end
mixed = [a, OpenStruct.new(x: 5), 3]
p mixed.map { |v| v.is_a?(OpenStruct) ? v.x : v }

class Named < Point
  def initialize(name, **rest)
    super(rest)
    self.label = name
  end

  def x = "x of #{label}: #{self[:x]}"
end
n = Named.new("n", x: 3)
p n, n.x, n.label, Named.superclass
n.freeze
begin
  n.label = 1
rescue FrozenError => e
  puts e.class
end
begin
  n.foo(1)
rescue NoMethodError => e
  p e.name
end

Loose = Class.new(OpenStruct) do
  def hello = "hello #{who}"
end
p Loose.new(who: "you").hello, Loose.new("a" => 1), Loose.new, Loose.new(nil)

module Deep
  class << self
    attr_accessor :kind
  end
  class Item < ::OpenStruct
    class << self
      def made = @made ||= []
    end

    def []=(name, value)
      self.class.made << name
      super
    end unless method_defined?(:nothing)

    def |(other) = self.class.new(other.to_h.merge(to_h))
  end
end
i = Deep::Item.new(a: 1)
i[:b] = 2
p i, i | Deep::Item.new(c: 3), Deep::Item.made

r = Point.new(x: 1)
r.me = r
p r

# An OpenStruct and one of a subclass compare by their members, whichever is the receiver.
class Same < OpenStruct; end
class Unlike < OpenStruct
  def ==(other) = false
end
class OwnTable < OpenStruct
  def table = { a: 5 }
end
plain = OpenStruct.new(a: 1)
sub = Same.new(a: 1)
p plain == sub, sub == plain, plain != sub, [plain].include?(sub), [sub].include?(plain)
p plain.eql?(sub), sub.eql?(plain), plain.hash == sub.hash, plain.hash == { a: 1 }.hash
p [plain, sub].uniq.size, { plain => 1 }[sub], { sub => 2 }[plain], [plain] - [sub]
p plain == Unlike.new(a: 1), Unlike.new(a: 1) == plain, plain == OwnTable.new(a: 1), sub == OwnTable.new(a: 1)
p plain == Same.new(a: 2), plain == Same.new, plain == 1, OpenStruct.new(a: 1.0) == sub, OpenStruct.new(a: 1.0).eql?(sub)
p OpenStruct.new(n: plain) == OpenStruct.new(n: sub), { k: plain } == { k: sub }
case sub
when plain then puts "the same members"
end

p sub.methods.include?(:a), sub.singleton_methods.sort, sub.methods(false).include?(:a=)
begin
  sub.a(1)
rescue ArgumentError => e
  puts e.message
end

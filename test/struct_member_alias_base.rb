Base = Struct.new(:a, :b) do
  def via_call = b
  def via_self = self.b
  def via_send = send(:b)
  def via_public_send = public_send(:b)
  def pair = [a, b]
end

class Aliased < Base
  alias_method :b, :a
end

class Keyword < Base
  alias b a
end

class Chain < Base
  alias_method :c, :b
  alias_method :b, :a
  alias_method :a, :c
end

class Plain < Base
end

base = Base.new(1, 2)
aliased = Aliased.new(1, 2)
keyword = Keyword.new(1, 2)
chain = Chain.new(1, 2)

[base, aliased, keyword, chain, Plain.new(1, 2)].each do |obj|
  p [obj.class, obj.via_call, obj.via_self, obj.via_send, obj.via_public_send, obj.pair, obj.a, obj.b]
end

p aliased.to_a
p aliased.b
aliased.b = 5
p [aliased.a, aliased.b, aliased.via_call]

Point = Data.define(:x, :y) do
  def sum = x + y
  def only_y = y
end

class Shifted < Point
  alias_method :y, :x
end

p Point.new(x: 1, y: 2).only_y
p Shifted.new(x: 1, y: 2).only_y
p Shifted.new(x: 1, y: 2).sum
p Shifted.new(x: 1, y: 2).y

# a member alias's Method shows no source position
B2 = Struct.new(:a, :b)
class C2 < B2
  alias b a
end
p C2.new(1, 2).method(:b).inspect.include?(".rb:")
p C2.instance_method(:b).inspect.include?(".rb:")

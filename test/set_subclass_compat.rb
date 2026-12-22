# A direct subclass of Set has Set::SubclassCompatible, whose inspect and to_s print the subclass's name
require "set"

class A < Set; end
class B < A; end
a = A.new([1, 2])
a << a
p a.inspect, A.new.to_s, B.new([3]).inspect
p Set.new([1]).inspect
s = Set.new
s << s
p s.inspect

class D < Set
  def inspect = "D!"
end
p D.new.inspect, D.new([1]).to_s

class E < Set
  def to_s = "E!"
  def size2 = size * 2
end
p E.new.to_s, E.new([1]).inspect, E.new([1, 2]).size2

p A.instance_method(:inspect).owner, A.new.method(:to_s).owner, Set.instance_method(:inspect).owner
p B.instance_method(:inspect).owner, A.ancestors.first(3), B.ancestors.first(4)
puts "#{A.new([5])}"
p A.new([1, "a"]).freeze.inspect

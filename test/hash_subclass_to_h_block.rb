# Hash#to_h with a block on a class under Hash, called on an object, on self
# and by a super.
class Plain < Hash
  def swap = to_h { |k, v| [v, k] }
  def pass(&b) = to_h(&b)
  def each_two = to_h { |k, v| yield k, v }
end
class Sup < Hash
  def to_h(&b) = super(&b)
end
class Bare < Hash
  def to_h = super
end
class Own < Hash
  def to_h = super { |k, v| [k.to_s, v] }
end

x = Plain[1 => 2, 3 => 4]
p x.to_h { |k, v| [v.to_s, k] }, x.swap, x.pass { |k, v| [k + v, nil] }
p x.each_two { |k, v| [k, v * 2] }
p [x, 1][0].to_h { |k, v| [v, k] }
y = Sup[a: 1, b: "s"]
p y.to_h, y.to_h.class, y.to_h { |k, v| [v, k] }
p Bare[1 => 2].to_h, Bare[1 => 2].to_h { |k, v| [v, k] }
p Own[a: 1].to_h, Own.new.to_h
begin
  x.to_h { |k, v| k }
rescue TypeError => e
  puts e.message
end

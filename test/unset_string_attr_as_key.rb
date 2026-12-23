# A String attribute never assigned on an object holds nil: a Hash key, and
# eql? nil.
class A
  attr_accessor :name
  def initialize(x = nil) = nil
  def table = { @name => 1 }
  def same = [@name.eql?(nil), @name.equal?(nil), @name == nil]
end
A.new.name = "s"
o = A.new

p({ o.name => 1 }, o.table)
h = { "a" => 0 }
h[o.name] = 2
p h, h[o.name], h.key?(nil)
p o.name.eql?(nil), o.same
x = o.name
p x.eql?(nil), x.eql?(x), x.eql?("s")
y = [1].empty? ? nil : "s"
p y.eql?(nil), y.eql?("s")
p o.name.hash == nil.hash, y.hash == nil.hash
p(({ A.new.name => "in parentheses" }))

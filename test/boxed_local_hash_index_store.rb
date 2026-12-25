# A local boxed by a write of nil beside a Hash, then stored into under a
# key of another kind: the Hash it holds widens where it is made
class Ring
  attr_reader :members, :data
  def initialize
    @members = [self]
    @data = { "seed" => "ok" }
  end
  def fill
    members.each { |obj| h = obj.data; h = nil if ARGV.size > 99; h[:late] = 42 }
  end
end
r = Ring.new
r.fill
p r.data
h = { "a" => 1 }
g = h
g = nil if ARGV.size > 99
g[:b] = "two"
p h
a = [1]
b = a
b = nil if ARGV.size > 99
b[1] = "s"
p a

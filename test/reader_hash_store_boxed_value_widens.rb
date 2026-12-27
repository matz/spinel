# A boxed value of a kind the Hash cannot hold, stored through a reader of
# the instance variable holding it, widens the Hash.
def y(v) = yield(v)
y("emi") { |v| v } if ARGV.size > 99
class Box
  def initialize(v) = @v = v
  def v = @v
end
class Ring
  attr_reader :members, :data
  def initialize
    @members = []
    @data = { "seed" => "ok" }
  end
  def fill(x)
    members[0] = self
    members.each { |obj| obj.data[Box.new("late").v] = y(x) { |v| v } }
  end
end
r = Ring.new
r.fill([])
p r.data
class R
  attr_reader :data
  def initialize = @data = { "seed" => "ok" }
end
q = R.new
q.data["late"] = y([1]) { |v| v }
q.data["s"] = y("t") { |v| v }
p q.data

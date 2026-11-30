# merge on a boxed Hash copies the receiver before the argument's to_hash
# runs, so a to_hash that changes the receiver does not show in the result.
class Conv
  def initialize(h) = @h = h
  def to_hash
    @h["late"] = true
    {"v" => 9}
  end
end
seed = {"a" => 1}
h = [seed, 1].first
p h.merge(Conv.new(seed))
p seed
seed2 = {"a" => 1}
h2 = [seed2, 1].first
p h2.merge({"x" => 2}, Conv.new(seed2))
d = Hash.new(0)
d["k"] = 1
b = [d, 1].first
m = b.merge({"j" => 2})
p m, m["none"]
begin
  [nil, {}].first.merge({})
rescue NoMethodError => e
  p e.class
end
begin
  b.merge(nil)
rescue TypeError => e
  p e.message
end

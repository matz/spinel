# A builtin's singleton alias called on a value that holds the class, not on
# the constant: NoMethodError until the alias statement has run, the
# builtin's answer after it, and any other value's own method all along.
class Plant
  def root(n) = "plant root #{n}"
  def stamp = :plant_stamp
end
def via(k) = k.root(25)
def stamp_of(k) = k.stamp.class
def try
  yield
rescue NoMethodError => e
  "NoMethodError: #{e.message}"
end
KS = [Integer, Plant.new]
holder = Struct.new(:k).new(Integer)
l = ->(k) { k.root(49) }
p try { via(Integer) }, try { stamp_of(Time) }, try { l.call(Integer) }
p via(Plant.new), stamp_of(Plant.new), l.call(Plant.new)
p try { KS[0].root(16) }, KS[1].root(16), try { holder.k.root(9) }
class << Time
  alias stamp now
end
class Integer
  class << self
    alias_method :root, :sqrt
  end
end
p via(Integer), stamp_of(Time), l.call(Integer)
p via(Plant.new), stamp_of(Plant.new), l.call(Plant.new)
p KS[0].root(16), KS[1].root(16), holder.k.root(9)
p try { via(Float) }, try { via(5) }, try { via(nil) }
k = Integer
p k.root(36), Integer.root(36)

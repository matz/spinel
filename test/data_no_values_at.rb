# values_at is Struct's: a Data instance has none.
Point = Data.define(:x, :y)
class Named < Data.define(:name)
  def all = values_at(0)
end
def try
  p yield
rescue NoMethodError => e
  puts e.message
end
pt = Point.new(1, 2)
try { pt.values_at(0) }
try { pt.values_at }
try { Named.new("n").all }
p pt.respond_to?(:values_at), pt.to_h.values_at(:x)

# a program's own, and a Struct's
class Own < Data.define(:a)
  def values_at(i) = [:own, i]
end
p Own.new(1).values_at(0), Struct.new(:a, :b).new(3, 4).values_at(1, 0)

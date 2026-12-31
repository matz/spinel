# A class that a Method object of const_get finds reaches an
# unknown `@k.new(v)`.
class Maker
  def initialize(k) = @k = k
  def make(v) = @k.new(v)
end
def give(k, v) = Maker.new(k).make(v).n
class Item
  def initialize(n) = @n = n
  def n = @n
end
class Fetched < Item
  def self.title = "fetched"
end
p Fetched.new(3).n + 1
p give(Object.method(:const_get).call("Fetched"), "fetched")
p ["Fetched"].map(&Object.method(:const_get)).map { |k| give(k, "mapped") }

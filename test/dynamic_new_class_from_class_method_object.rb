# A class that a Method object of `class` answers reaches an unknown
# `@k.new(v)`.
class Maker
  def initialize(k) = @k = k
  def make(v) = @k.new(v)
end
def give(k, v) = Maker.new(k).make(v).n
class Item
  def initialize(n) = @n = n
  def n = @n
end
class Read < Item
  def self.title = "read"
end
p Read.new(4).n + 1
p give(Read.new(5).method(:class).call, "read")
p Object.const_get(ARGV.empty? ? :Read : :Item).name

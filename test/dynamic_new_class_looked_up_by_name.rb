# A class found by its name at run time reaches an unknown `@k.new(v)`, though
# the program spells the name in no more than a String.
class Maker
  def initialize(k) = @k = k
  def make(v) = @k.new(v)
end
def give(k, v) = Maker.new(k).make(v).n
class Item
  def initialize(n) = @n = n
  def n = @n
end
class Looked < Item
  def self.title = "looked"
end
class Sym < Item
  def self.title = "sym"
end
p Looked.new(3).n + Sym.new(4).n
p give(Object.const_get("Looked"), "looked")
p give(Object.const_get(ARGV.empty? ? :Sym : :Looked), "sym")

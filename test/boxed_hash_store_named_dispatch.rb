# A store into what a call on a boxed receiver answers, where a class the
# receiver never is has a method of the name that hands its own argument
# back through a helper: the store is in the Hash the call made, and the
# Hash another call hands a method of the name stays as it is
class Link
  def initialize(s) = @s = s
  def to_s = "link:#{@s}"
  def self.wrap(o) = o.is_a?(Link) ? o : Link.new(o)
  def merge(oth)
    rel = Link.wrap(oth)
    rel
  end
end

class Bag
  def merge(other) = { bag: 1 }
end

def join(held, attributes) = held.merge(attributes)

def late(held, more)
  made = held.merge(more)
  made = nil if ARGV.size > 99
  made["late"] = 1
  made
end

puts Link.new("a").merge("b")
puts Link.new("a").merge(Link.new("c"))
helds = [{ room: 3 }, Bag.new, Link.new("d"), 4]
p join(helds[0], { a: 1 }.select { |_, v| v > 0 })
p late(helds[0], { b: 1 })
p late(helds[1], { b: 1 })
p helds[0]

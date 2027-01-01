# Enumerable has no join, index or reverse: those are Array's. An object with
# an #each of its own answers them only where its class defines them.
class Bag
  include Enumerable
  def initialize(*a) = @a = a
  def each(&b) = (@a.each(&b); self)
  def text = join(" ")
  def at(x) = self.index(x)
end
class Joined < Bag
  def join(s = "") = "own" + to_a.join(s)
  def index(x = nil, &b) = b ? to_a.index(&b) : to_a.index(x)
  def reverse = Joined.new(*to_a.reverse)
end
class Plain
  def each = (yield 1; yield 2; self)
end
def try(n)
  p [n, yield]
rescue NoMethodError => e
  puts "#{n}: #{e.message}"
end
b = Bag.new("b", "a")
try(:join) { b.join("-") }
try(:index) { b.index("a") }
try(:block) { b.index { |v| v == "a" } }
try(:reverse) { b.reverse }
try(:own) { b.text }
try(:self) { b.at("a") }
try(:safe) { b&.join("/") }
try(:send) { b.send(:join, "/") }
try(:sym) { [b].map(&:reverse) }
try(:sorted) { b.sort.join("-") }
try(:sorted) { b.sort.reverse }
try(:find) { b.find_index("a") }
try(:walk) { b.reverse_each.to_a.join }
[Bag.new(3, 1), Joined.new(3, 1), [3, 1], Plain.new].each do |x|
  try(:join) { x.join(",") }
  try(:index) { x.index(1) }
  try(:block) { x.index { |v| v == 1 } }
  try(:reverse) { x.reverse.to_a }
  try(:map) { x.map { |v| v + 1 } }
  p x.respond_to?(:join), x.respond_to?(:index), x.respond_to?(:reverse)
end

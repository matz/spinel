# The message of a NoMatchingPatternError is made without asking the program's
# == again: the arm that missed ran it once.
class K
  attr_reader :n
  def initialize(n) = @n = n
  def ==(o)
    $calls += 1
    o.is_a?(K) && n == o.n
  end
  def inspect = "K#{n}"
end

class Held
  def initialize(v) = @v = v
  def ask(x) = case x; in ^(@v) then 1 end
end

$calls = 0
def count(label, message = true)
  $calls = 0
  yield
  puts "#{label}: #{$calls} matched"
rescue NoMatchingPatternError => e
  calls = $calls
  puts "#{label}: #{calls} #{message ? e.message : e.class}"
end

def pin(x, v) = case x; in ^v then 1 end
def right(x, v) = (x => ^v)
def capture(x, v) = case x; in ^v => y then y end
def alternative(x, v) = case x; in ^v | 7 then 1 end
def literal(x) = case x; in 1 then 1 end
def guard(x, v, g) = case x; in ^v if g then 1 end
def element(x, v) = case x; in [^v, Integer] then 1 end
def value(x, v) = case x; in { k: ^v } then 1 end
def find(x, v) = case x; in [*, ^v, *] then 1 end
def inner(x, v) = case x; in [^v | 7, Integer] then 1 end
def inner_array(x, v) = case x; in [[^v] | 7, Integer] then 1 end

a = [K.new(1)]
b = [K.new(2)]
count("pin") { pin(a, b) }
count("pin matched") { pin(a, [K.new(1)]) }
count("right") { right(a, b) }
count("hash") { pin({ a: K.new(1) }, { a: K.new(2) }) }
count("object") { pin(K.new(1), K.new(2)) }
count("another kind") { pin(a, 5) }
count("capture") { capture(a, b) }
count("alternative") { alternative(a, b) }
count("ivar") { Held.new(b).ask(a) }
[K.new(1), 5].each { |x| count("literal") { literal(x) } }

# where the check that failed is not known, the message names the subject alone
count("guard", false) { guard(a, b, true) }
count("guard false", false) { guard(a, [K.new(1)], false) }
count("element", false) { element([a, 1], b) }
count("value", false) { value({ k: a }, b) }
count("find", false) { find([a, 3], b) }
count("inner", false) { inner([a, 1], b) }
count("inner array", false) { inner_array([[a], 1], b) }

# a comparison that runs no program code keeps the whole message
count("integers") { element([[1], 1], [2]) }
count("length") { element([a], b) }
count("scalar element") { element(["x", 1], "y") }

# start_with? and end_with? take any number of candidates: a list whose length only the run knows is spread whole,
# however long it is, on a String, a Symbol or a value that may be either.
many = ARGV.empty? ? (1..12).map { |i| "x#{i}" } + ["he", "lo"] : ["x"]
none = many.first(12)
few = many.last(ARGV.size + 2)
str = many.empty? ? "" : "hello"
held = ["hello", :hello, 3][ARGV.size]

p "hello".start_with?(*many), "hello".end_with?(*many)
p str.start_with?(*many), str.end_with?(*none)
p :hello.start_with?(*many), :hello.end_with?(*none)
p held.start_with?(*many), held.end_with?(*none)
p str.start_with?(*few), held.end_with?(*few), str.start_with?(*[]), held.end_with?(*many.first(0))

# beside other candidates, and more than one list
p str.start_with?("he", *none), str.start_with?(*none, "he"), str.end_with?(*none, *few), held.start_with?(*none, *none)

# a method that forwards its arguments
def head?(s, *list) = s.start_with?(*list)
p head?("hello", *many), head?(:hello, *none), head?("hello"), head?(held, *many)
p str.public_send(:start_with?, *many), held.send(:end_with?, *none), str&.end_with?(*many)

# Regexps among them, and a value that is no candidate, looked at only where none before it matches
p str.start_with?(*none, /hel+/), held.start_with?(*(none + [/x/]))
def refused
  yield
rescue TypeError, NoMethodError => e
  puts "#{e.class}: #{e.message}"
end
refused { p str.start_with?(*(none + [5])) }
refused { p held.end_with?(*(none + [nil])) }
refused { p str.start_with?(*(many + [5])) }
three = [1, "a"][ARGV.size]
refused { p three.start_with?(*many) }

# the list and its neighbours run once, in order
def say(x) = (puts "say #{x.size}"; x)
p say(str).start_with?(say("q"), *say(none), say("he"))
p say(held).end_with?(*say(many))

# a class with a method of the name, among Strings
class Tag
  def start_with?(*list) = "tag #{list.size}"
end
class Pair
  def end_with?(a, b) = "pair #{a} #{b}"
end
[Tag.new, "hello", :hello, "x3"].each { |v| p v.start_with?(*many) }
[Tag.new, "hello"].each { |v| p v.start_with?(*say(none), "he") }
[Pair.new, "hello"].each { |v| p v.end_with?(*few) }
["hello", Pair.new].each do |v|
  p v.end_with?(*many)
rescue ArgumentError => e
  puts e.message
end

# A program's own method of the name takes the block with any count
class BlockProbe
  def start_with?(a, b = 0, c = 0, d = 0, e = 0, f = 0, g = 0, h = 0, i = 0)
    block_given? ? yield : :missing
  end

  def end_with?(*r)
    block_given? ? yield(r.size) : :missing
  end
end

def block_probe_list(n) = ARGV.empty? ? Array.new(n, "h") : []
def block_probe_none = ARGV.empty? ? nil : proc { 1 }

kept = proc { |n = :d| [n, :kept] }
[1, 8, 9, 12].each do |n|
  list = block_probe_list(n)
  [BlockProbe.new, "hello"].each do |r|
    p((r.start_with?(*list) { :received } rescue $!.message))
    p r.end_with?(*list) { |k| k }
    p r.end_with?(*list, &kept)
    p r.end_with?("o", *list, &block_probe_none)
  end
end

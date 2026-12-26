# A class method called on a Class value takes the arguments of its own
# class's method: a class the receiver cannot be has a method of the same
# name whose parameter is of another type, and neither call hinders the other.
class Counter
  def self.make(v) = v + 1
  def self.pair(a, b) = a * b
  def self.opt(v, by: 2) = v * by
end

class Word
  def self.make(v) = v.upcase
  def self.pair(a, b) = "#{a}#{b}"
  def self.opt(v, by: "!") = v + by
end

class Name < Word
end

class Loud < Word
  def self.make(v) = super + "!"
end

p Counter.make(1), Counter.pair(2, 3), Counter.opt(4), Counter.opt(4, by: 3)
[Word, Name, Loud].each { |k| p k.make("m") }
p [Word, Name].map { |k| k.pair("a", :b) }
k = [Word, Loud][ARGV.size]
p k.make("x"), k.opt("y"), k.opt("y", by: "?")
h = { name: Name, loud: Loud }
h.each { |n, c| puts "#{n} #{c.make(n.to_s)}" }

def build(kind) = kind.make("built")
p build(Word), build(Loud)

class Holder
  def initialize(kind) = @kind = kind
  def run(v) = @kind.make(v)
end
p Holder.new(Name).run("held")

# a value that may be either class takes both
def either(kind, v) = kind.make(v)
p either(Counter, 5), either(Word, "w")

# a name only the other class has
class Counter
  def self.only(v) = v - 1
end
p Counter.only(3)
begin
  [Word, Name].each { |c| p c.only("s") }
rescue NoMethodError => e
  puts e.message
end

# a value that holds no class at all, beside a class with a method of the name
class Bag
  def self.[](n) = n + 1
  def self.take(n) = n * 2
end
p Bag[1], Bag.take(2)
w = [{ "a" => 1 }, [1, 2, 3]]
p w.first["a"], w.last[1], w.last.take(2)

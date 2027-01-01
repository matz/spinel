# A builtin converts an argument through a method_missing that answers to_str
# or to_int, where nothing in the program calls a conversion itself.
class Text
  def initialize(s) = @s = s
  def method_missing(name, *args) = name == :to_str ? @s : super
  def respond_to_missing?(name, priv = false) = name == :to_str
end

class Count
  def initialize(n) = @n = n
  def method_missing(name, *args) = name == :to_int ? @n : super
  def respond_to_missing?(name, priv = false) = name == :to_int
end

class SubCount < Count
end

# (with no respond_to_missing?, it is asked all the same)
class Bare
  def method_missing(name, *args)
    case name
    when :to_str then "e"
    when :to_int then 1
    else super
    end
  end
end

class Wrong
  def method_missing(name, *args) = :other
  def respond_to_missing?(name, priv = false) = name == :to_str || name == :to_int
end

def report
  p yield
rescue TypeError => e
  puts e.message
end

p "a" + Text.new("t")
p "a".dup << Text.new("t")
p "abc".include?(Text.new("b")), "abc".start_with?(Text.new("a")), "abc".index(Text.new("c"))
p "a-b".split(Text.new("-")), "abc".sub(Text.new("b"), "x")
p File.join("a", Text.new("b")), ["a", "b"].join(Text.new("-"))
p [1, 2, 3][Count.new(2)], [1, 2, 3].first(SubCount.new(2)), "abc"[Count.new(1)]
p "ab" * Count.new(2), Array.new(Count.new(2), 7), (1..3).first(Count.new(1))
p "h" + Bare.new, [5, 6][Bare.new]

# A boxed one converts too.
mixed = [Text.new("t"), Count.new(1), 0]
p "a" + mixed[0], [5, 6][mixed[1]]

report { "a" + Count.new(1) }
report { [5, 6][Text.new("t")] }
report { "a" + Wrong.new }
report { [5, 6][Wrong.new] }

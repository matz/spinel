# spinel: gc-stress
# A container compares its elements by the == a program gives Symbol, Integer,
# true or Range; the same value is equal before that == runs.
class Symbol; def ==(o) = o.to_s == to_s; end
class Integer; def ==(o) = o.to_s == to_s; end
class TrueClass; def ==(o) = o.to_s == "yes"; end
class Range; def ==(o) = o.to_s == to_s; end

S = Struct.new(:m)
D = Data.define(:m)
T = Struct.new(:x, :y)

# members and elements, in both directions
[[:a, "a"], [1, "1"], [true, :yes], [1..2, "1..2"], [:a, :b], [1, 2], [1, 1.0]].each do |a, b|
  p [a, b]
  p [S.new(a) == S.new(b), S.new(b) == S.new(a), S.new(a) != S.new(b)]
  p [D.new(m: a) == D.new(m: b), D.new(m: b) == D.new(m: a)]
  p [[a] == [b], [b] == [a], [a] != [b], [[a]] == [[b]]]
  p [{ k: a } == { k: b }, { "k" => a } == { "k" => b }, { k: b } == { k: a }]
  p [[a, 9].include?(b), [9, a].index(b), [a, a].rindex(b), [a, 9].count(b), [b, 9].include?(a)]
  x = [9, a, 8]
  p [x.delete(b), x]
  p [[[a, 5]].assoc(b), [[5, a]].rassoc(b)]
  p [{ k: a }.value?(b), { k: a }.key(b), { k: a }.rassoc(b), { k: b }.rassoc(a)]
  p [[a, b].uniq, [a, 9] - [b], [a, 9] & [b], [a, 9] | [b]]
end

# Arrays and Hashes of one element type
p [1, 2] == ["1", "2"], [1, 2] == [1, 3], [1, 2] != ["1", "2"]
p [1, 2].include?("2"), [1, 2].index("2"), [1, 2].find_index("3"), [1, 2, 2].rindex("2"), [1, 2, 2].count("2")
ints = [1, 2, 1]
p ints.delete("1"), ints, ints.delete("7")
p({ "a" => 1 } == { "a" => "1" }, { 1 => 2 } == { 1 => 3 }, { "a" => 1 }.value?("1"), { "a" => 1 }.key("1"))
p T.new(1, 2) == T.new(1, 2), T.new(1, 2) == T.new(1, 3), T.new(1, 2) == T.new("1", "2")
p [1, 2].each.include?("2"), [1, 2].each.find_index("2")
runs = [1, "1", 2, :_alone, "2", :_separator, :b, "b"]
stored = runs.chunk { |x| x }
p runs.each.chunk { |x| x }.to_a, stored.next, stored.next, stored.next
[runs, [[1, 2], [3]]].each { |a| p a.chunk { |x| x }.to_a }

# === and <=> keep the builtin compare of an Integer and a Symbol
p 1 === "1", :a === "a", [1] === ["1"], [1] <=> ["1"], [1, 2].any?("1"), [:a].any?("a")
p({ k: 1 }.any?([:k, "1"]), { k: 1 }.count([:k, "1"]), { a: 1 }.assoc("a"))

# eql? does not ask it
p S.new(1).eql?(S.new("1")), S.new(:a).eql?(S.new("a")), [1].eql?(["1"]), [:a].eql?(["a"])

# The same through a boxed Array and an Enumerable class of the program.
class Bag
  include Enumerable
  def initialize(a) = @a = a
  def each = @a.each { |x| yield x }
end
def held(x) = ARGV.size > 5 ? 0 : x
p held([:a, :b]).include?("b"), held([:a, :b]).count("a"), held([:a, 1]).find_index("a")
p held(Bag.new([:a, :b, :a])).count("a"), held(Bag.new([:a, :b])).include?("b"), held(Bag.new([:a, :b])).find_index("b")

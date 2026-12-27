# count(value) on an object of the program's read out of a mixed Array
# counts the elements its #each yields that are == the value: it answered 0.
class Words
  include Enumerable

  def initialize(*words) = @words = words

  def each
    @words.each { |w| yield w }
  end
end

class Pairs
  include Enumerable

  def each
    yield 1, 2
    yield 3, 4
    yield 1, 2
  end
end

Point = Struct.new(:x, :y)

w = [Words.new("ab", "cd", "ab"), 1].first
p w.count("ab")
p w.count("zz")
p w.count
p w.count { |e| e > "b" }
p [Pairs.new, 1].first.count([1, 2])
p [Words.new(1, 2.0, 1.0, nil), 1].first.count(1)
p [Words.new(1, nil, nil), 1].first.count(nil)
p [Point.new(3, 3), 1].first.count(3)

class Plain
end

begin
  [Plain.new, 1].first.count("ab")
rescue NoMethodError => e
  puts e.message
end

# A min or max block that answers nil raises the comparison's ArgumentError
# where a class's own each yields the elements, as an Array's does.
class Array
  def min
    :mine
  end
end

class Ones
  include Enumerable
  def each
    puts "first"
    yield 3
    puts "second"
    yield 1
    puts "third"
    yield 2
  end
end

class Pairs
  include Enumerable
  def each
    yield :b, 2
    yield "a", 1
  end
end

class Own < Hash
  def each
    yield 3
    yield 1
  end
end

def failure
  yield
rescue ArgumentError => e
  "#{e.class}: #{e.message}"
end

puts failure { Ones.new.min { nil } }
puts failure { Ones.new.max { nil } }
puts failure { Pairs.new.min { |a, b| nil } }
puts failure { Pairs.new.max { |a, b| nil } }
puts failure { Own.new.min { nil } }
puts failure { Own.new.max { nil } }

# nil for one pair only, after the block has answered numbers
class Words
  include Enumerable
  def each
    yield 4
    yield 2
    yield "x"
  end
end
puts failure { Words.new.min { |a, b| a <=> b } }
puts failure { Words.new.max { |a, b| a <=> b } }

# answers that are numbers, and one element, which is never compared
p Ones.new.min { |a, b| a <=> b }
p Ones.new.max { |a, b| a <=> b }
p Own.new.min { |a, b| b <=> a }
p Pairs.new.max { |a, b| a[1] <=> b[1] }

class One
  include Enumerable
  def each
    yield 7
  end
end
# an answer is compared with 0 whatever its own nil? does
class Answer
  def initialize(n) = @n = n
  def nil? = raise("nil? asked")
  def <(other) = @n < other
  def >(other) = @n > other
end
p Ones.new.min { |a, b| Answer.new(a <=> b) }
p Ones.new.max { |a, b| Answer.new(a <=> b) }
p Pairs.new.minmax { |a, b| Answer.new(a[1] <=> b[1]) }

p One.new.min { nil }
p One.new.max { nil }
p [2, 1].min

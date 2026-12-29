# A block argument that may be nil and is otherwise no callable: TypeError
# from Enumerable's methods too, on a receiver that a method answers
class Pair
  include Enumerable
  def each
    yield 3
    yield 1
  end
end
def list = [3, 1]
def table = { a: 1, b: 2 }
def span = (1..3)
def pair = Pair.new

def t
  p yield
rescue TypeError => e
  puts e.message
end

five = [5][ARGV.size]
word = ["s"][ARGV.size]
t { list.minmax(&five) }
t { list.min_by(&five) }
t { list.count(&word) }
t { list.partition(&five) }
t { table.count(&five) }
t { table.minmax(&word) }
t { span.each_with_index(&five) }
t { span.minmax(&five) }
t { pair.minmax(&five) }
t { pair.group_by(&word) }
t { pair.any?(&five) }

none = [5][ARGV.size + 1]
t { list.minmax(&none) }
t { list.count(&none) }
t { table.count(&none) }
t { pair.minmax(&none) }

# A method of Enumerable called on a value that is no collection raises under
# the name the program called, also where a class of the program includes
# Enumerable.
class Bag
  include Enumerable
  def each
    yield 1
    yield 2
  end
end

class Plain
end

class Walks
  def each
    yield 5
  end
end

def tallied(x) = x.tally
def indexed(x)
  seen = []
  x.each_with_index { |a, i| seen << [a, i] }
  seen
end
def grouped(x) = x.group_by { |a| a }
def folded(x) = x.each_with_object([]) { |a, m| m << a }
def walked(x)
  seen = []
  x.each { |a| seen << a }
  seen
end

VALUES = [Bag.new, [3], 4..5, { a: 1 }, Plain.new, 3, nil, "s", :a, 1.5, true, 2**70, 1r, Time.at(0), Plain, Comparable]

def try(v)
  p yield(v)
rescue NoMethodError => e
  p e.name
  puts e.message
end

VALUES.each { |v| try(v) { |x| tallied(x) } }
VALUES.each { |v| try(v) { |x| indexed(x) } }
VALUES.each { |v| try(v) { |x| grouped(x) } }
VALUES.each { |v| try(v) { |x| folded(x) } }
VALUES.each { |v| try(v) { |x| walked(x) } }

# an each of its own does not make a class Enumerable
try(Walks.new) { |x| tallied(x) }

# an error from inside a class's each keeps its own name
class Broken
  include Enumerable
  def each
    yield 1
    3.each { }
  end
end
try(Broken.new) { |x| tallied(x) }

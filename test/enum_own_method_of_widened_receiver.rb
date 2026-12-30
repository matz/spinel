# A class's own method of an Enumerable name answers for its object where the parameter takes an Array elsewhere.
class Own
  include Enumerable
  def initialize(*a) = @a = a
  def each(&b) = @a.each(&b)
  def flat_map(&b) = [:flat_map, b.call(1)]
  def group_by(&b) = [:group_by, b.call(1)]
  def partition(&b) = [:partition, b.call(1)]
  def each_with_object(o, &b) = [:each_with_object, o]
  def filter_map(&b) = [:filter_map, b.call(1)]
  def min_by(&b) = [:min_by, b.call(1)]
  def inject(&b) = [:inject, b.call(1, 2)]
  def tally = [:tally]
  def detect(&b) = [:detect, b.call(1)]
end
L = [Own.new(1, 2), 3]
def flat(e) = e.flat_map { |x| [x, 0] }
def group(e) = e.group_by { |x| x > 4 }
def part(e) = e.partition { |x| x > 4 }
def with(e) = e.each_with_object([]) { |x, m| m << x }
def filter(e) = e.filter_map { |x| x + 1 if x < 5 }
def least(e) = e.min_by { |x| -x }
def fold(e) = e.inject { |x, y| x + y }
def count(e) = e.tally
def find(e) = e.detect { |x| x > 4 }
p flat(L[0]), flat([4, 5])
p group(L[0]), group([4, 5])
p part(L[0]), part([4, 5])
p with(L[0]), with([4, 5])
p filter(L[0]), filter([4, 5])
p least(L[0]), least([4, 5])
p fold(L[0]), fold([4, 5])
p count(L[0]), count([4, 5])
p find(L[0]), find([4, 5])
# (a yield's type goes by where it stands)
def first_big = p(yield.group_by { |x| x })
first_big { [3, 1] }
first_big { ["b", "a"] }

# A method called on what the block answers, an Array at one call and an object of the program at another.
class Own
  include Enumerable
  def initialize(*a) = @a = a
  def each(&b) = @a.each(&b)
  def flat_map(&b) = [:flat_map, b.call(1)]
  def group_by(&b) = [:group_by, b.call(1)]
  def map(&b) = [:map, b.call(1)]
  def to_a = [:to_a]
  def include?(x) = :own
  def tally = [:tally]
end
class Plain
  include Enumerable
  def each = (yield 7; yield 8; self)
end
L = [Own.new(1, 2), Plain.new, 3]
def flat = yield.flat_map { |x| [x, 0] }
def group = [yield.group_by { |x| x }]
def mapped = (yield).map { |x| x }
def list = yield.to_a
def has = yield.include?(4)
def count = yield.tally
def sorted = yield.sort_by { |x| x.to_s }
def one = yield.first(1)
def safe = yield&.first(1)
p flat { [4, 5] }, flat { L[0] }, flat { L[1] }, flat { ["b"] }
p group { [4, 5] }, group { L[0] }, group { L[1] }, group { ["b"] }
p mapped { [4, 5] }, mapped { L[0] }, mapped { L[1] }, mapped { ["b"] }
p list { [4, 5] }, list { L[0] }, list { L[1] }, list { { a: 1 } }
p has { [4, 5] }, has { L[0] }, has { L[1] }, has { 1..5 }
p count { [4, 5] }, count { L[0] }, count { L[1] }, count { ["b"] }
p sorted { [5, 4] }, sorted { L[0] }, sorted { L[1] }, sorted { ["b", "a"] }
p one { [4, 5] }, one { L[0] }, one { L[1] }, one { ["b"] }
p safe { [4, 5] }, safe { L[1] }, safe { nil }

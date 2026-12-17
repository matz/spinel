# A super from a reopened Array, Hash or Range method of a name Enumerable
# has reaches Enumerable's method; where the builtin has one of its own
# (a Hash's select, a Range's count), Enumerable's walks the elements.
class Array
  def map = [:arr, super]
  def select = [:arr, super]
  def count(x) = [:c, super]
  def min_by = [:mb, super]
  def each_slice(n) = [:es, super(n) { |s| s }]
end
p [1, 2].map { |v| v * 2 }
p [1, 2].select { |v| v > 1 }
p [1, 2, 2].count(2)
p [3, 1].min_by { |v| v }
p [1, 2, 3].each_slice(2)
class Hash
  def select = [:hash, super]
  def reject = [:rej, super]
  def count = [:h, super]
  def any? = [:any, super]
  def sort_by = [:sb, super]
end
h = {1 => 2, 3 => 0}
p h.select { |k, v| v > 1 }
p h.reject { |k, v| v > 1 }
p h.count
p h.any? { |k, v| v > 1 }
p h.sort_by { |k, v| v }
class Range
  def count = [:rc, super]
  def min_by = [:rmb, super]
end
p (1..4).count
p (1..4).min_by { |v| -v }

# A super into a method Hash has from Enumerable, in a Hash subclass
class H < Hash
  def flat_map(*a, &b) = super(*a, &b)
  def each_with_object(m, &b) = super(m, &b)
  def group_by(&b) = super
  def partition(&b) = super
  def reduce(*a, &b) = super(*a, &b)
  def zip(*a) = super(*a)
  def take_while(&b) = super
  def min_by(&b) = super
  def to_set = super
  def tally = super
  def each_with_index(&b) = super(&b)
  def sort_by(&b) = super(&b)
  def select(&b) = super
end
h = H.new
h[:a] = 1
h[:b] = 2
p h.flat_map { |k, v| [k, v] }, h.each_with_object([]) { |kv, m| m << kv }
p h.group_by { |k, v| v.odd? }, h.partition { |k, v| v > 1 }, h.reduce { |a, b| a + b }
p h.zip([1, 2]), h.take_while { |k, v| v < 2 }, h.min_by { |k, v| -v }
p h.to_set, h.tally, h.sort_by { |k, v| -v }, h.select { |k, v| v > 1 }.to_a
p h.each_with_index { |kv, i| p kv, i }
p h.each_with_index.to_a

# a String Range walked by a block that leaves, where the program gives Enumerator an each of its own
class Enumerator
  def each = block_given? ? yield("wrong") : self
end
r = "a"..(ARGV.empty? ? "c" : nil)
p r.map { |x| break x }
p r.collect { |x| break x }
p r.select { |x| break x }
p r.filter { |x| break x }
p r.find_all { |x| break x }
p r.reject { |x| break x }
p r.filter_map { |x| break x }
p r.sort_by { |x| break x }
p r.uniq { |x| break x }
p r.flat_map { |x| break x }
p r.collect_concat { |x| break x }
p r.group_by { |x| break x }
p r.partition { |x| break x }
p r.minmax_by { |x| break x }
p r.inject { |x| break x }
p r.reduce { |x| break x }
p r.sum { |x| break x }
p r.min_by { |x| break x }
p r.max_by { |x| break x }
p r.each_with_object([]) { |x, _| break x }
p r.each_slice(2) { |x| break x }
p r.each_cons(2) { |x| break x }
p r.zip([1]) { |x| break x }

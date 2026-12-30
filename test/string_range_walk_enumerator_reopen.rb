# a String Range walked by a block that leaves, where the program gives Enumerator methods of those names
class Enumerator
  def group_by = :enumerator
  def flat_map = :enumerator
  def collect_concat = :enumerator
  def min_by(*) = :enumerator
  def partition = :enumerator
  def map = :enumerator
end
r = "a"..(ARGV.empty? ? "c" : nil)
p r.group_by { |x| break x }
p r.flat_map { |x| break x }
p r.collect_concat { |x| break x }
p r.min_by { |x| break x }
p r.min_by(2) { |x| break x }
p r.partition { |x| break x }
p r.map { |x| break x }
p r.max_by { |x| break x }
p r.each.group_by

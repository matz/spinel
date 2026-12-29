# An iteration answers the table: what only reads that answer leaves the
# table's literal the whole of it.
class C
  T = { a: 1, b: 2 }
  t = T.each { |k, v| v }
  p t.size, t[:a], t.map { |k, v| v + 1 }, (T.each { |k, v| v }).keys
  T.each { |n, v| define_method(n) { v } }
  p T.each { |k, v| k }
  def self.table = T.each { |k, v| v }
end
p C.new.a, C.new.b, C.table

class L
  T = %w[a b]
  T.each { |n| attr_accessor n }
  T.each_with_index { |n, i| define_method("#{n}_at") { i } }
  def each_name = T.each { |x| yield x }
end
p L.new.b_at
L.new.each_name { |x| p x }

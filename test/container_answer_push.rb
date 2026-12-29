# A push onto an Array read out of what a container's method answers reaches the
# Array where it was built, whatever its kind.
def show(name)
  puts "#{name} #{yield.inspect}"
rescue TypeError => e
  puts "#{name}: #{e.message}"
end

def a_each
  d = [1]
  v = [d].each { |r| r.size }
  v[0] << "s"
  d
end
show("each") { a_each }
def a_each_with_index
  d = [1]
  v = [d].each_with_index { |r, i| i }
  v[0] << "s"
  d
end
show("each_with_index") { a_each_with_index }
def a_each_entry
  d = [1]
  v = [d].each_entry { |r| r.size }
  v[0] << "s"
  d
end
show("each_entry") { a_each_entry }
def a_reverse_each
  d = [1]
  v = [d].reverse_each { |r| r.size }
  v[0] << "s"
  d
end
show("reverse_each") { a_reverse_each }
def a_each_index
  d = [1]
  v = [d].each_index { |i| i }
  v[0] << "s"
  d
end
show("each_index") { a_each_index }
def a_each_slice
  d = [1]
  v = [d].each_slice(1) { |r| r.size }
  v[0] << "s"
  d
end
show("each_slice") { a_each_slice }
def a_each_cons
  d = [1]
  v = [d].each_cons(1) { |r| r.size }
  v[0] << "s"
  d
end
show("each_cons") { a_each_cons }
def a_push
  d = [1]
  v = [[2]].push(d).reverse
  v[0] << "s"
  d
end
show("push") { a_push }
def a_append
  d = [1]
  v = [[2]].append(d).rotate
  v[0] << "s"
  d
end
show("append") { a_append }
def a_unshift
  d = [1]
  v = [[2]].unshift(d)
  v[0] << "s"
  d
end
show("unshift") { a_unshift }
def a_prepend
  d = [1]
  v = [[2]].prepend(d)
  v[0] << "s"
  d
end
show("prepend") { a_prepend }
def a_insert
  d = [1]
  v = [[2]].insert(0, d)
  v[0] << "s"
  d
end
show("insert") { a_insert }
def a_concat
  d = [1]
  v = [d].concat([[2]])
  v[0] << "s"
  d
end
show("concat") { a_concat }
def a_concat_arg
  d = [1]
  v = [].concat([d])
  v[0] << "s"
  d
end
show("concat_arg") { a_concat_arg }
def a_sort_bang
  d = [1]
  v = [d].sort!
  v[0] << "s"
  d
end
show("sort_bang") { a_sort_bang }
def a_reverse_bang
  d = [1]
  v = [[2], d].reverse!
  v[0] << "s"
  d
end
show("reverse_bang") { a_reverse_bang }
def a_rotate_bang
  d = [1]
  v = [[2], d].rotate!
  v[0] << "s"
  d
end
show("rotate_bang") { a_rotate_bang }
def a_shuffle_bang
  d = [1]
  v = [d].shuffle!
  v[0] << "s"
  d
end
show("shuffle_bang") { a_shuffle_bang }
def a_sort_by_bang
  d = [1]
  v = [d].sort_by! { |r| r.size }
  v[0] << "s"
  d
end
show("sort_by_bang") { a_sort_by_bang }
def a_select_bang
  d = [1]
  v = ([[2, 3], d].select! { |r| r.size == 1 } || [])
  v[0] << "s"
  d
end
show("select_bang") { a_select_bang }
def a_keep_if
  d = [1]
  v = [d].keep_if { |r| r.size == 1 }
  v[0] << "s"
  d
end
show("keep_if") { a_keep_if }
def a_reject_bang
  d = [1]
  v = ([[2, 3], d].reject! { |r| r.size == 2 } || [])
  v[0] << "s"
  d
end
show("reject_bang") { a_reject_bang }
def a_delete_if
  d = [1]
  v = [d].delete_if { |r| r.empty? }
  v[0] << "s"
  d
end
show("delete_if") { a_delete_if }
def a_uniq_bang
  d = [1]
  v = ([d, [1]].uniq! || [])
  v[0] << "s"
  d
end
show("uniq_bang") { a_uniq_bang }
def a_compact_bang
  d = [1]
  v = ([d, nil].compact! || [])
  v[0] << "s"
  d
end
show("compact_bang") { a_compact_bang }
def a_take_while
  d = [1]
  v = [d].take_while { |r| r.size == 1 }
  v[0] << "s"
  d
end
show("take_while") { a_take_while }
def a_drop_while
  d = [1]
  v = [d].drop_while { |r| r.empty? }
  v[0] << "s"
  d
end
show("drop_while") { a_drop_while }
def a_min_n
  d = [1]
  v = [d, [2]].min(1)
  v[0] << "s"
  d
end
show("min_n") { a_min_n }
def a_max_n
  d = [1]
  v = [d, [0]].max(1)
  v[0] << "s"
  d
end
show("max_n") { a_max_n }
def a_min_by_n
  d = [1]
  v = [d].min_by(1) { |r| r.size }
  v[0] << "s"
  d
end
show("min_by_n") { a_min_by_n }
def a_max_by_n
  d = [1]
  v = [d].max_by(1) { |r| r.size }
  v[0] << "s"
  d
end
show("max_by_n") { a_max_by_n }
def a_minus
  d = [1]
  v = [d, [2]] - [[2]]
  v[0] << "s"
  d
end
show("minus") { a_minus }
def a_and
  d = [1]
  v = [d, [2]] & [[1]]
  v[0] << "s"
  d
end
show("and") { a_and }
def a_difference
  d = [1]
  v = [d, [2]].difference([[2]])
  v[0] << "s"
  d
end
show("difference") { a_difference }
def a_union
  d = [1]
  v = [[2]].union([d]).reverse
  v[0] << "s"
  d
end
show("union") { a_union }
def a_intersection
  d = [1]
  v = [d].intersection([[1]])
  v[0] << "s"
  d
end
show("intersection") { a_intersection }
def a_replace
  d = [1]
  v = [].replace([d])
  v[0] << "s"
  d
end
show("replace") { a_replace }
def a_fill
  d = [1]
  v = [nil].fill(d)
  v[0] << "s"
  d
end
show("fill") { a_fill }
def a_slice_bang
  d = [1]
  v = [d, [2]].slice!(0, 1)
  v[0] << "s"
  d
end
show("slice_bang") { a_slice_bang }
def a_values
  d = [1]
  v = { a: d }.values
  v[0] << "s"
  d
end
show("values") { a_values }
def a_grep
  d = [1]
  v = [d].grep(Array)
  v[0] << "s"
  d
end
show("grep") { a_grep }
def a_grep_v
  d = [1]
  v = [d].grep_v(String)
  v[0] << "s"
  d
end
show("grep_v") { a_grep_v }
def a_map
  d = [1]
  v = [d].map { |r| r }
  v[0] << "s"
  d
end
show("map") { a_map }
def a_flat_map
  d = [1]
  v = [[d]].flat_map { |r| r }
  v[0] << "s"
  d
end
show("flat_map") { a_flat_map }
def a_filter_map
  d = [1]
  v = [d].filter_map { |r| r }
  v[0] << "s"
  d
end
show("filter_map") { a_filter_map }
def a_minmax
  d = [1]
  v = [d].minmax
  v[0] << "s"
  d
end
show("minmax") { a_minmax }
def a_dup
  d = [1]
  v = [d].dup
  v[0] << "s"
  d
end
show("dup") { a_dup }
def a_itself
  d = [1]
  v = [d].itself
  v[0] << "s"
  d
end
show("itself") { a_itself }
def a_star
  d = [1]
  v = [d] * 2
  v[0] << "s"
  d
end
show("star") { a_star }
def a_then_
  d = [1]
  v = [d].then { |x| x }
  v[0] << "s"
  d
end
show("then_") { a_then_ }

def h_each
  d = [1.5]
  h = { a: d }.each { |k, v| k }
  h[:a] << :t
  d
end
show("hash each") { h_each }
def h_each_pair
  d = [1.5]
  h = { a: d }.each_pair { |k, v| k }
  h[:a] << :t
  d
end
show("hash each_pair") { h_each_pair }
def h_each_key
  d = [1.5]
  h = { a: d }.each_key { |k| k }
  h[:a] << :t
  d
end
show("hash each_key") { h_each_key }
def h_each_value
  d = [1.5]
  h = { a: d }.each_value { |v| v.size }
  h[:a] << :t
  d
end
show("hash each_value") { h_each_value }
def h_each_with_index
  d = [1.5]
  h = { a: d }.each_with_index { |kv, i| i }
  h[:a] << :t
  d
end
show("hash each_with_index") { h_each_with_index }
def h_merge_bang
  d = [1.5]
  h = { a: d }.merge!({ b: [2] })
  h[:a] << :t
  d
end
show("hash merge_bang") { h_merge_bang }
def h_merge_bang_arg
  d = [1.5]
  h = { b: [2] }.merge!({ a: d })
  h[:a] << :t
  d
end
show("hash merge_bang_arg") { h_merge_bang_arg }
def h_update
  d = [1.5]
  h = { a: d }.update({ b: [2] })
  h[:a] << :t
  d
end
show("hash update") { h_update }
def h_select_bang
  d = [1.5]
  h = ({ a: d, b: [] }.select! { |k, v| v.size == 1 } || {})
  h[:a] << :t
  d
end
show("hash select_bang") { h_select_bang }
def h_keep_if
  d = [1.5]
  h = { a: d }.keep_if { |k, v| k }
  h[:a] << :t
  d
end
show("hash keep_if") { h_keep_if }
def h_reject_bang
  d = [1.5]
  h = ({ a: d, b: [] }.reject! { |k, v| v.empty? } || {})
  h[:a] << :t
  d
end
show("hash reject_bang") { h_reject_bang }
def h_delete_if
  d = [1.5]
  h = { a: d }.delete_if { |k, v| v.empty? }
  h[:a] << :t
  d
end
show("hash delete_if") { h_delete_if }
def h_compact_bang
  d = [1.5]
  h = ({ a: d, b: nil }.compact! || {})
  h[:a] << :t
  d
end
show("hash compact_bang") { h_compact_bang }
def h_replace
  d = [1.5]
  h = { b: [2] }.replace({ a: d })
  h[:a] << :t
  d
end
show("hash replace") { h_replace }
def h_filter
  d = [1.5]
  h = { a: d }.filter { |k, v| k }
  h[:a] << :t
  d
end
show("hash filter") { h_filter }
def h_rehash
  d = [1.5]
  h = { a: d }.rehash
  h[:a] << :t
  d
end
show("hash rehash") { h_rehash }
def h_compare
  d = [1.5]
  h = { a: d }.compare_by_identity
  h[:a] << :t
  d
end
show("hash compare") { h_compare }
def h_transform_keys_bang
  d = [1.5]
  h = { b: d }.transform_keys! { |k| :a }
  h[:a] << :t
  d
end
show("hash transform_keys_bang") { h_transform_keys_bang }
def h_transform_values
  d = [1.5]
  h = { a: d }.transform_values { |v| v }
  h[:a] << :t
  d
end
show("hash transform_values") { h_transform_values }
def h_transform_values_bang
  d = [1.5]
  h = { a: d }.transform_values! { |v| v }
  h[:a] << :t
  d
end
show("hash transform_values_bang") { h_transform_values_bang }
def h_dup
  d = [1.5]
  h = { a: d }.dup
  h[:a] << :t
  d
end
show("hash dup") { h_dup }
def h_sort_to_h
  d = [1.5]
  h = { a: d }.sort_by { |k, v| k }.to_h
  h[:a] << :t
  d
end
show("hash sort_to_h") { h_sort_to_h }
def h_hash_br
  d = [1.5]
  h = Hash[[[:a, d]]]
  h[:a] << :t
  d
end
show("hash hash_br") { h_hash_br }

# through a multiple assignment
def both
  a = [1]
  b = [2]
  x, y = [a, b].each { |r| r.size }
  x << "s"
  y << :t
  [a, b]
end
show("both") { both }
def one
  a = [1]
  x, = [a].push([2])
  x << nil
  a
end
show("one") { one }

# in a class, chained
class Rows
  def initialize = @rows = []
  def add(r) = @rows.push(r)
  def tag(s) = @rows.each { |r| r.size }.each { |r| r << s }
  attr_reader :rows
end
a = [1]
b = [2.5]
t = Rows.new
t.add(a).last << :x
t.add(b)
t.tag("t")
p a, b, t.rows

def firsts(rows) = rows.each_with_index { |r, i| r.size + i }
c = [1]
firsts([c])[0] << "s"
p c
h = { k: c }
h.each_pair { |k, v| v.size }.each_value { |v| v << nil }
p c, h

# nothing is stored through the answer
n = [1, 2]
rows = [n]
rows.each { |r| r.size }
p rows[0].sum, n

# a splat among the elements a store puts in, a block's answers put in place of
# the values, and a local on one side of an `||`
def splat_push
  a = [1]
  b = [2]
  rows = [[0]].push([9], *[a, b])
  rows[2] << "s"
  rows[3] << :t
  c = [3]
  front = [[0]].unshift(*[c])
  front[0] << "u"
  p a, b, c
end
splat_push
def values_replaced
  a = [1]
  h = { a: nil }
  x = h.transform_values! { a }
  x[:a] << "s"
  p a, h
end
values_replaced
def local_leaf
  a = [1]
  x = [a].each { }
  v = nil || x
  v[0] << "s"
  p a
end
local_leaf
def sixteen(q)
  a = [1]
  v = case q
      when 1 then [[1]].each { }
      when 2 then [[2]].each { }
      when 3 then [[3]].each { }
      when 4 then [[4]].each { }
      when 5 then [[5]].each { }
      when 6 then [[6]].each { }
      when 7 then [[7]].each { }
      when 8 then [[8]].each { }
      when 9 then [[9]].each { }
      when 10 then [[10]].each { }
      when 11 then [[11]].each { }
      when 12 then [[12]].each { }
      when 13 then [[13]].each { }
      when 14 then [[14]].each { }
      when 15 then [[15]].each { }
      else [a].each { }
      end
  v[0] << "s"
  p a
end
sixteen(0)

# A delegator's forward, `t.m(*args, &block)`, on a receiver of more than
# one builtin class: each count of the rest is the call with that many
# arguments, with the block where the caller gave one, and a count no
# class takes raises as the value's own class does.
def f_reverse(t, *a, &b) = t.reverse(*a, &b)
def f_sort(t, *a, &b) = t.sort(*a, &b)
def f_minmax(t, *a, &b) = t.minmax(*a, &b)
def f_max(t, *a, &b) = t.max(*a, &b)
def f_min(t, *a, &b) = t.min(*a, &b)
def f_first(t, *a, &b) = t.first(*a, &b)
def f_sum(t, *a, &b) = t.sum(*a, &b)
def f_include(t, *a, &b) = t.include?(*a, &b)
def f_size(t, *a, &b) = t.size(*a, &b)
def f_to_a(t, *a, &b) = t.to_a(*a, &b)
def f_upcase(t, *a, &b) = t.upcase(*a, &b)
def f_each_slice(t, *a, &b) = t.each_slice(*a, &b)

def show(label)
  v = yield
  puts "#{label}: #{v.inspect}"
rescue => e
  puts "#{label}: #{e.class}: #{e.message}"
end

def array_or_range(n) = n == 0 ? [3, 1, 2] : (1..4)
def array_or_string(n) = n == 0 ? [3, 1, 2] : "hello"

2.times do |i|
  x = array_or_range(i)
  show("reverse") { f_reverse(x) }
  show("reverse 1") { f_reverse(x, 1) }
  show("sort") { f_sort(x) }
  show("sort blk") { f_sort(x) { |p, q| q <=> p } }
  show("sort 1") { f_sort(x, 1) }
  show("sort 1 blk") { f_sort(x, 1) { |p, q| q <=> p } }
  show("sort 2") { f_sort(x, 1, 2) }
  show("minmax") { f_minmax(x) }
  show("minmax blk") { f_minmax(x) { |p, q| q <=> p } }
  show("minmax 1") { f_minmax(x, 1) }
  show("max") { f_max(x) }
  show("max blk") { f_max(x) { |p, q| q <=> p } }
  show("max 2") { f_max(x, 2) }
  show("max 2 blk") { f_max(x, 2) { |p, q| q <=> p } }
  show("min") { f_min(x) }
  show("min blk") { f_min(x) { |p, q| q <=> p } }
  show("min 2") { f_min(x, 2) }
  show("min 2 blk") { f_min(x, 2) { |p, q| q <=> p } }
  show("first") { f_first(x) }
  show("first 2") { f_first(x, 2) }
  show("sum") { f_sum(x) }
  show("sum 10") { f_sum(x, 10) }
  show("sum blk") { f_sum(x) { |v| v * 2 } }
  show("sum 10 blk") { f_sum(x, 10) { |v| v * 2 } }
  show("sum 1 2") { f_sum(x, 1, 2) }
  show("include") { f_include(x, 2) }
  show("size") { f_size(x) }
  show("to_a") { f_to_a(x) }
  show("each_slice") { r = []; f_each_slice(x, 2) { |s| r << s }; r }
  show("each_slice 0") { f_each_slice(x) { |s| s } }
end

2.times do |i|
  x = array_or_string(i)
  show("reverse") { f_reverse(x) }
  show("reverse blk") { f_reverse(x) { |v| v } }
  show("reverse 1") { f_reverse(x, 1) }
  show("reverse 1 blk") { f_reverse(x, 1) { |v| v } }
  show("sort") { f_sort(x) }
  show("sort blk") { f_sort(x) { |p, q| q <=> p } }
  show("sort 1") { f_sort(x, 1) }
  show("minmax") { f_minmax(x) }
  show("minmax blk") { f_minmax(x) { |p, q| q <=> p } }
  show("minmax 1") { f_minmax(x, 1) }
  show("upcase") { f_upcase(x) }
  show("size") { f_size(x) }
  show("size 1") { f_size(x, 1) }
  show("include") { f_include(x, i == 0 ? 2 : "ell") }
end

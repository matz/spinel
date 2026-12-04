# A delegator's `t.m(*args, &block)` on a typed builtin receiver, the rest
# and the block the method's own: one call per args.size, the block on it
# where the caller gave one. Names whose splat was refused with a block
# (fill, member?, key?, split, tr, ...), a Range receiver, a block that moves
# the counts (fill), and a reader whose `&nil` found no route (Hash#first).

def try
  p yield
rescue ArgumentError, TypeError => e
  puts "#{e.class}: #{e.message}"
end

def count_of(t, *a, &b) = t.count(*a, &b)
def include_of(t, *a, &b) = t.include?(*a, &b)
def join_of(t, *a, &b) = t.join(*a, &b)
try { count_of([3, 1, 2]) }
try { count_of([3, 1, 2], 1) }
try { count_of([3, 1, 2]) { |x| x > 1 } }
try { include_of([3, 1, 2], 1) }
try { include_of([3, 1, 2]) }
try { join_of([3, 1, 2]) }
try { join_of([3, 1, 2], "-") { |x| x } }

def fill_of(t, *a, &b) = t.fill(*a, &b)
try { fill_of([3, 1, 2], 7) }
try { fill_of([3, 1, 2], 7, 1) }
try { fill_of([3, 1, 2]) { |i| i * 10 } }
try { fill_of([3, 1, 2], 1) { |i| i * 10 } }
try { fill_of([3, 1, 2]) }
try { fill_of([3, 1, 2], 1, 2, 3) { |i| i } }

def member_of(t, *a, &b) = t.member?(*a, &b)
def hmember_of(t, *a, &b) = t.member?(*a, &b)
def rmember_of(t, *a, &b) = t.member?(*a, &b)
try { member_of([3, 1, 2], 2) }
try { member_of([3, 1, 2], 5) { |x| x } }
try { hmember_of({1 => 2}, 1) }
try { rmember_of(1..4, 3) }
try { member_of([3, 1, 2]) }

def key_of(t, *a, &b) = t.key?(*a, &b)
def value_of(t, *a, &b) = t.value?(*a, &b)
def has_key_of(t, *a, &b) = t.has_key?(*a, &b)
h = {1 => 2, 3 => 4}
try { key_of(h, 3) }
try { key_of(h, 2) { |x| x } }
try { value_of(h, 4) }
try { has_key_of(h, 1, 2) }

def first_of(t, *a, &b) = t.first(*a, &b)
def to_a_of(t, *a, &b) = t.to_a(*a, &b)
try { first_of(h) }
try { first_of(h, 1) }
try { to_a_of(h) }
try { to_a_of(h) { |x| x } }

def cover_of(t, *a, &b) = t.cover?(*a, &b)
def entries_of(t, *a, &b) = t.entries(*a, &b)
def grep_of(t, *a, &b) = t.grep(*a, &b)
def all_of(t, *a, &b) = t.all?(*a, &b)
def begin_of(t, *a, &b) = t.begin(*a, &b)
r = (1..4)
try { cover_of(r, 2) }
try { cover_of(r, 9) { |x| x } }
try { cover_of(r) }
try { entries_of(r) }
try { entries_of(r, 1) }
try { grep_of(r, 2..3) }
try { grep_of(r, 2..3) { |x| x * 10 } }
try { all_of(r) }
try { all_of(r) { |x| x > 2 } }
try { begin_of(r) }
try { begin_of(r) { |x| x } }

def split_of(t, *a, &b) = t.split(*a, &b)
def tr_of(t, *a, &b) = t.tr(*a, &b)
try { split_of("a b c") }
try { split_of("a-b-c", "-") }
try { split_of("a-b-c", "-", 2) }
try { split_of("a b") { |x| print x, ";" } }
try { tr_of("hello", "el", "ip") }
try { tr_of("hello", "el") }

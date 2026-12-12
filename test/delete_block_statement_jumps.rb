# The block `delete` runs when it finds nothing keeps its leading statements
# when one of them is a loop or a lambda whose `next` is its own: only a
# `next` that leaves the block itself takes them out of the splice.
a = [1, 2, 3]
r = a.delete(5) { |k| i = 0; while i < 3; i += 1; next if i == 1; puts i; end; :none }
p r
p a
h = { a: 1 }
r = h.delete(:z) { |k| j = 0; until j >= 2; j += 1; next if j == 1; puts "j=#{j}"; end; "miss #{k}" }
p r
a = [1, 2, 3]
x = 0
r = a.delete(9) { |k| x += 10; -> { next 5 }; x += 1; x }
p r
p x
a = [1, 2]
s = 0
r = a.delete(9) { |k| s += 1; for q in [1, 2, 3]; next if q == 2; s += q; end; s }
p r, s
# A `next` of the block's own runs the whole body: the leading statements
# before it, and the value after it when it is not taken.
def blk_call(a) = yield(a)
def miss_arg(flag) = [1, 2].delete("x") { puts "lead"; blk_call(flag ? (next 7) : 1) { |y| y }; 9 }
def miss_if(flag) = [1, 2].delete(5) { |k| puts "lead #{k}"; next k * 2 if flag; 9 }
def miss_hash(flag) = { a: 1 }.delete(:b) { |k| puts "lead #{k}"; next if flag; k }
def miss_fetch(flag) = [1, 2].fetch(9) { |i| puts "lead #{i}"; next i if flag; -1 }
[true, false].each { |fl| p miss_arg(fl), miss_if(fl), miss_hash(fl), miss_fetch(fl) }
def miss_values(flag) = [1, 2].fetch_values(0, 9) { |i| puts "lead #{i}"; next i * 2 if flag; -i }
def miss_int(flag) = { 1 => 2 }.delete(5) { |k| y = k * 7; next y if flag; -y }
def miss_float(flag) = { a: 1.5 }.delete(:zz) { |k| f = k.to_s.size * 1.25; next f * 2 if flag; f }
[true, false].each { |fl| p miss_values(fl), miss_int(fl), miss_float(fl) }

# A stored Enumerator's each given a block that takes each step's values
# as one Array: a rest parameter (`|*r|`), a forwarded Proc or Method
# (`&pr`, which forwards as `|*args|`), or a Symbol's proc (`&:name`). The
# block was shaped for the compiled walk, which packs the values into the
# Array it reads; a collector Enumerator (a blockless transform_keys, map
# or map!) runs the block as a proc at run time, handing the values one by
# one, and the block read a value as the Array: nil, an empty rest, or
# a crash.
def t; yield; rescue => e; "#{e.class}: #{e.message}"; end
def take(&b) = b
sb = take(&:upcase)
e1 = { "a" => 1 }.transform_keys
p t { e1.each(&sb) }
e2 = { a: 1 }.transform_keys
p t { e2.each(&:succ) }
e3 = [1, 2].map!
p t { e3.each(&:succ) }, e3.size
e4 = { "b" => 2 }.transform_keys
p t { e4.each(&:upcase) }
pr2 = proc { |a, *r| [a, r].inspect }
e5 = { a: 1 }.transform_keys
p t { e5.each(&pr2) }
e6 = [10, 20].map
p t { e6.each { |*r| r.inspect } }
p t { e6.each { |x| x + 1 } }
e7 = { a: 1, b: 2 }.map
p t { e7.each { |*r| r } }
p t { e7.each { |k, v| [k, v] } }
pr3 = proc { |*r| r }
p t { e7.each(&pr3) }
up = :upcase.to_proc
e8 = %w[x y].map
p t { e8.each(&up) }

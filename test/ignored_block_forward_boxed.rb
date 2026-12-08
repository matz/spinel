# A block handed on to a builtin that runs none (compact, rotate, flatten,
# transpose, rehash, Enumerable's lazy and chain), on a value of more than
# one class: the call is the blockless one, whether the block is given or
# nil.
def show
  p yield
rescue => e
  puts "#{e.class}: #{e.message}"
end
def cp(t, &b) = t.compact(&b)
def ro(t, &b) = t.rotate(&b)
def fl(t, &b) = t.flatten(&b)
def tr(t, &b) = t.transpose(&b)
def rh(t, &b) = t.rehash(&b)
def lz(t, &b) = t.lazy(&b).to_a
def ch(t, &b) = t.chain(&b).to_a
def mk(i) = [[3, nil, 2], { a: nil, b: 1 }, 1..3, "s", [[1, 2], [3, 4]]][i]
5.times do |i|
  show { cp(mk(i)) }
  show { cp(mk(i)) { raise "ran" } }
  show { ro(mk(i)) { raise "ran" } }
  show { fl(mk(i)) }
  show { fl(mk(i)) { raise "ran" } }
  show { tr(mk(i)) { raise "ran" } }
  show { rh(mk(i)) { raise "ran" } }
  show { lz(mk(i)) }
  show { lz(mk(i)) { raise "ran" } }
  show { ch(mk(i)) { raise "ran" } } unless i == 3
end

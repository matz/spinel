# Data#with on a receiver whose class the compiler knows takes every key
# CRuby's does: a String naming a member, a key the run computes (a Symbol
# or a String, evaluated in its place with the other arguments), a `**`
# operand with String keys, and a key no member has is CRuby's ArgumentError
# raised after the arguments ran, naming each as its #inspect writes it, a
# key of another kind its TypeError.
P = Data.define(:x, :y)

def tick(v)
  puts "tick #{v}"
  v
end

def try
  p yield
rescue ArgumentError, TypeError => e
  puts "#{e.class}: #{e.message}"
end

node = P.new(x: 1, y: 2)
try { node.with("x" => 5) }
try { node.with(**{ zz: 1 }) }
try { node.with(**{ "y" => 7 }) }
k = :x
try { node.with(k => tick(3), y: tick(4)) }
h = { y: 9 }
try { node.with(k => 8, **h) }
s = "y"
try { node.with(s => 10) }
[nil, 42, :zz].each { |b| try { node.with(b => tick(5)) } }
try { node.with(tick(:x) => tick(:v)) }
try { node.with(x: 1, k => 2) }
p node

# every argument runs before a key is judged, where the call sits in a block
# and its arguments are not hoisted ahead of it
def tock(i)
  puts "tock #{i}"
  i
end

list = [P.new(x: 1, y: 2)]
list.each do |n|
  bad = [:nil, :sym].first == :nil ? nil : :x
  begin
    p n.with(bad => tock(6), y: tock(7))
  rescue TypeError => e
    puts "#{e.class}: #{e.message}"
  end
  begin
    p n.with(nil => tock(8), **{ y: tock(9) })
  rescue TypeError => e
    puts "#{e.class}: #{e.message}"
  end
end

# a key no member has is named as CRuby's #inspect writes it, a String in
# quotes, a Symbol as the Symbol, each in its place among the others; a key
# of another kind is the TypeError once every argument ran, ahead of the
# unknown ones; and a String naming a member sets it over the Symbol that
# does, whichever came first (CRuby merges the overrides over the members,
# where the Symbol already sits, so the String is walked after it)
try { node.with(z: 1, y: 2, "s" => 3) }
try { node.with(s => 10, "zz" => 11) }
try { node.with(**{ "zz" => 1 }) }
try { node.with("z" => 1, z: 2) }
try { node.with("a b" => 1, :"c d" => 2) }
try { node.with(zz: tick(10), nil => tick(11)) }
try { node.with(nil => tick(12), zz: tick(13)) }
try { node.with("x" => 1, x: 2) }
try { node.with(x: 2, "x" => 1) }
try { node.with(s => 3, y: 4) }

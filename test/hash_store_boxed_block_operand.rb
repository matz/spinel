# Hash#store on a boxed receiver with a `&` operand: the store takes no
# block, so it stores and answers the value; the operand still runs in
# order and is converted, a value no block can be is CRuby's TypeError
def y(v) = yield(v)
y("emi") { |v| v } if ARGV.size > 99
fs = [proc { }, :to_s]
h = {}
w = y(h) { |v| v }.store((puts "key"; 7), (puts "value"; 8), &(puts "blk"; fs[1]))
p w, h
x = ARGV.size > 99 ? "s" : {}
b = ARGV.size > 99 ? :a : proc { }
p x.store(1, 2, &b), x
n = 5
n = :to_s if ARGV.size > 99
begin
  x.store(3, 4, &n)
rescue TypeError => e
  p e.message
end
p x

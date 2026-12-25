# A call whose argument never returns has no value, so a call or an operator
# that takes it as an operand never runs either.
def same(v) = v
def with_block(v) = yield(v)
def add(a, b) = a + b

$count = 0
def tick(x)
  $count += 1
  x
end

p catch(:z) { 1 + with_block((nil; throw(:z, 3))) { |v| v } }
p catch(:z) { 1 + same(throw(:z, 4)) }
p catch(:z) { "a" + same(same(throw(:z, "q"))) }
p catch(:z) { 1.5 + add(1, throw(:z, 5)) }
p catch(:z) { tick(1) + same(tick(throw(:z, $count))) }
p $count

def fail_in_sum
  1 + same(raise("no value"))
end
begin
  fail_in_sum
rescue => e
  puts e.message
end

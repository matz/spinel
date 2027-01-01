# to_h(&b), transform_values!(&b) and transform_keys!(&b) where b is nil when
# the call runs: the call without a block. to_h ran the nil as a block, and the
# Enumerator of the other two was the copying method's, whose walk left the
# Hash as it was.
S = Struct.new(:a, :b)
def pairs(x, &b) = x.to_h(&b)
mixed = { a: 1, "b" => 2 }
p pairs(mixed) { |k, v| [v, k] }, pairs([[1, 2]]) { |k, v| [v, k] }
p pairs(mixed), pairs([[1, 2]]), pairs(nil), pairs(S.new(1, 2)), pairs([[3, 4]].each)
p pairs(mixed).equal?(mixed)
[[1], "s"].each do |x|
  p pairs(x)
rescue TypeError, NoMethodError => e
  puts "#{e.class}: #{e.message}"
end

def values!(x, &b) = x.transform_values!(&b)
def keys!(x, &b) = x.transform_keys!(&b)
h = { a: 1, "b" => 2 }
x = [h, 1][ARGV.size]   # a Hash the compiler does not know as one
values!(x) { |v| v + 1 }
e = values!(x)
p e.class, e.size, e, h
p e.each { |v| v * 10 }.equal?(h), h
keys!(x).with_index { |k, i| "#{k}#{i}" }
p h

n = { a: 1, b: 2 }      # and one it does
values!(n) { |v| v + 1 }
p values!(n), values!(n).each { |v| v * 10 }, n
p keys!(n).each { |k| k.to_s }, n
frozen = { a: 1 }.freeze
p values!(frozen)
begin
  values!(frozen).each { |v| v }
rescue FrozenError => e
  puts e.message
end

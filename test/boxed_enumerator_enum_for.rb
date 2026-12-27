# each and enum_for on an Enumerator held as a boxed value do not list its
# members first: a generator may have no end.
def pass(v) = yield(v)
pass("s") { |v| v } if ARGV.size > 99
Pair = Struct.new(:a, :b)
endless = Enumerator.new { |y| n = 0; loop { y << (n += 1) } }
short = [7, 8, 9].each
[Pair.new(1, 2), endless, short, [4, 5].each_slice(1), "str", nil].each do |v|
  p pass(v) { |x| x }.enum_for.first(2)
  p pass(v) { |x| x }.to_enum.first(1)
  p pass(v) { |x| x }.each.first(2)
rescue NoMethodError => e
  p e.name
end
e = pass(short) { |x| x }.each
p e.next, e.next, e.size
p pass(short) { |x| x }.each.inspect

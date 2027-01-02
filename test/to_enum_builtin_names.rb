# to_enum / enum_for of a builtin's own iterator, by name: the Enumerator the blockless call answers. Many names raised
# NoMethodError, "undefined method 'to_enum' for an instance of Array".
def t(n)
  puts "#{n}: #{yield.inspect}"
rescue => e
  puts "#{n}: #{e.class}: #{e.message}"
end
a = [3, 1, 2]
t(1) { a.to_enum(:each_entry).to_a }
t(2) { a.to_enum(:map).with_index { |x, i| x * i } }
t(3) { a.to_enum(:flat_map).each { |x| [x, x] } }
t(4) { a.to_enum(:select).each { |x| x > 1 } }
t(5) { a.to_enum(:reject).with_index { |x, i| i == 0 } }
t(6) { a.to_enum(:filter_map).each { |x| x * 2 if x > 1 } }
t(7) { a.to_enum(:find).each { |x| x < 3 } }
t(8) { a.to_enum(:find_index).each { |x| x == 2 } }
t(9) { a.to_enum(:group_by).each { |x| x.odd? } }
t(10) { a.to_enum(:partition).each { |x| x > 1 } }
t(11) { a.to_enum(:min_by).each { |x| -x } }
t(12) { a.to_enum(:sort_by).each { |x| -x } }
t(13) { a.to_enum(:index).each { |x| x == 1 } }
t(14) { a.to_enum(:cycle).first(4) }
t(15) { a.to_enum(:cycle, 2).to_a }
t(16) { a.to_enum(:combination, 2).to_a }
t(17) { a.to_enum(:permutation, 2).first(2) }
t(18) { b = [1, 2, 3]; [b.to_enum(:map!).each { |x| x + 1 }, b] }
t(19) { b = [1, 2, 3]; [b.to_enum(:delete_if).each { |x| x == 2 }, b] }
h = { a: 1, b: 2 }
t(20) { h.to_enum(:each_key).to_a }
t(21) { h.to_enum(:each_value).to_a }
t(22) { h.to_enum(:transform_values).each { |v| v + 1 } }
t(23) { h.to_enum(:map).each { |k, v| [v, k] } }
t(24) { h.to_enum(:select).each { |k, v| v > 1 } }
t(25) { "ab".to_enum(:each_grapheme_cluster).to_a }
t(26) { "ab".enum_for(:each_codepoint).to_a }
t(27) { (1..4).to_enum(:map).each { |x| x * 2 } }
t(28) { (1..4).to_enum(:select).each(&:even?) }
t(29) { 1.to_enum(:upto, 3).to_a }
t(30) { 3.enum_for(:downto, 1).to_a }
t(31) { [a.to_enum(:map).inspect, a.to_enum(:cycle, 2).inspect, h.to_enum(:each_key).inspect, 1.to_enum(:upto, 3).inspect] }
def boxed(x) = x.to_enum(:map).each { |v| v }
t(33) { [boxed([1, 2]), boxed({ a: 1 }), boxed(1..2)] }
t(34) { e = [1, 2, 3].to_enum(:group_by); e.each { |x| x.odd? } }
t(35) { { a: 1, b: 2 }.to_enum(:partition).each { |k, v| v > 1 } }

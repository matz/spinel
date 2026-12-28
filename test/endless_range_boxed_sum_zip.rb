# sum, uniq, zip with a block and find_index(v) on an endless Range held as
# any object read it one member at a time
def t(name)
  puts "#{name}: #{yield.inspect}"
rescue StandardError => e
  puts "#{name}: #{e.class}: #{e.message}"
end
class Holder
  attr_accessor :v
end
def held(x) = (h = Holder.new; h.v = "s"; h.v = x; h)
R = [1.., "z"]
O = held(3...nil)
t("sum") { R[0].sum { |x| break x if x > 5; x } }
t("sum seed") { r = 0; R[0].sum(0.5) { |x| r += x; break r if x > 5; x } }
t("sum rest") { R[0].sum { |*x| break x if x[0] > 5; 1 } }
t("sum attr") { O.v.sum { |x| next x if x < 5; break x } }
t("sum raise") { R[0].sum { |x| raise ArgumentError, "at #{x}" if x > 3; x } }
t("uniq") { R[0].uniq { |x| break x if x > 5; x % 2 } }
t("uniq two") { O.v.uniq { |x, y| break [x, y] if x > 5; x } }
t("uniq rest") { R[0].uniq { |*x| break x if x[0] > 5; x } }
t("find_index") { [R[0].find_index(7), O.v.find_index(7), O.v.find_index(3), R[0].find_index(4.0)] }
t("zip one") { R[0].zip([10, 20]) { |a| break a if a[0] > 1 } }
t("zip past") { R[0].zip([10, 20]) { |a| break a if a[0] > 3 } }
t("zip two") { R[0].zip([10, 20]) { |a, b| break [a, b] if a > 1 } }
t("zip many") { r = []; O.v.zip([1], %w[a b]) { |a| r << a; break r if a[0] > 4 } }
t("zip range") { R[0].zip(5..) { |a, b| break [a, b] if a > 4 } }
t("zip boxed") { R[0].zip(O.v) { |a, b| break [a, b] if a > 4 } }
t("zip enum") { R[0].zip([7, 8].each) { |a, b| break [a, b] if a > 1 } }
t("zip endless enum") { e = Enumerator.new { |y| i = 0; loop { y << (i += 2) } }; R[0].zip(e) { |a, b| break [a, b] if a > 4 } }
t("zip hash") { R[0].zip({ a: 1 }) { |a, b| break [a, b] } }
t("arrays") { a = [[1, 2, 2], 5][0]; [a.sum { |x| x * 2 }, a.uniq { |x| x }, a.find_index(2), a.find_index(9)] }
t("closed") { a = [1..3, 5][0]; r = []; a.zip([4]) { |x| r << x }; [a.sum { |x| x * 2 }, a.uniq { |x| x % 2 }, a.find_index(9), r] }
t("hash") { h = [{ a: 1, b: 2 }, 5][0]; r = []; h.zip([4]) { |x| r << x }; [h.sum { |k, v| v }, h.uniq { |k, v| 1 }, r] }
t("no zip") { [5, "a"][0].zip([1]) { |a| a } }

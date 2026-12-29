# to_h with a block on an Array nothing is put in: the block is never run,
# whatever it would answer, and the Hash is empty.
def t(name)
  puts "#{name}: #{yield.inspect}"
rescue TypeError, ArgumentError, NoMethodError, RuntimeError => e
  puts "#{name}: #{e.class}: #{e.message}"
end
t("empty body") { [].to_h { } }
t("a pair") { [].to_h { |x| [x, 1] } }
t("no pair") { [].to_h { |x| x } }
t("a missing method") { [].to_h { |x| x.foo } }
t("nil") { [].to_h { |x| nil } }
t("raise") { [].to_h { raise "no" } }
t("next") { [].to_h { |x| next } }
t("next pair") { [].to_h { |x| next [x, 1] if x; nil } }
t("break") { [].to_h { |x| break 1 } }
t("two parameters") { [].to_h { |a, b| [b, a] } }
t("parentheses") { ([]).to_h { } }
t("size") { [].to_h { }.size }
t("merge") { [].to_h { }.merge({ a: 1 }) }
t("stored") { h = [].to_h { }; h[:a] = 2; h["b"] = 3; h }
t("local") { a = []; a.to_h { } }
t("local, a pair") { a = []; a.to_h { |x| [x, x] } }
t("local, given twice") { a = []; a = [] if a.size > 0; a.to_h { |x| x } }
t("local, filled before") { a = []; a << 1 << 2; a.to_h { |x| [x, x * 2] } }
t("local, filled after") { a = []; h = a.to_h { |x| x }; a << 1; [h, a] }
t("local, no pair") { a = []; a << 1; a.to_h { |x| x } }
t("local, strings") { a = []; a.push("k"); a.to_h { |s| [s.to_sym, s.size] } }
def given(a) = a.to_h { |x| [x, 1] }
def default(a = []) = a.to_h { |x| [x, 1] }
t("given") { [given([]), given([:a]), given([1, 2])] }
t("default") { [default, default(["z"])] }
t("nil element") { [nil].to_h { } }

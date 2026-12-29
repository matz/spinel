# each_slice, each_cons, inject and sort_by on an endless Range that comes
# from an Array or an attribute walk it until the block leaves.
def t(name)
  puts "#{name}: #{yield.inspect}"
rescue StandardError => e
  puts "#{name}: #{e.class}: #{e.message}"
end
class Box
  attr_accessor :v
  def initialize(v) = @v = v
end
B = Box.new("s"); B.v = (1..)
L = [5.., "z"]
# nested walks
t("nested") { r = []; L[0].each_slice(2) { |a| B.v.each_cons(2) { |b| break if b[0] > 2; r << [a, b] }; break if a[0] > 7 }; r }
t("nested same") { r = []; L[0].each_slice(2) { |a| L[0].each_slice(3) { |b| r << a + b; break }; break if a[0] > 7 }; r }
t("inject in slice") { r = []; L[0].each_slice(2) { |a| r << a.inject(100) { |s, x| s + x }; break if a[0] > 8 }; r }
t("slice in inject") { L[0].inject([]) { |s, x| L[0].each_slice(2) { |a| s << a; break }; break s if x > 6; s } }
# kept windows are their own
t("kept") { r = []; L[0].each_cons(3) { |a| a << 0; r << a; break if r.size == 3 }; r }
t("inject pair") { L[0].inject(0) { |s, (a, b)| break [s, a, b] if a > 7; s + a } }
t("inject none") { n = 0; L[0].inject(1) { n += 1; break n if n > 4 } }
t("inject one") { n = 0; L[0].inject(1) { |s| n += 1; break s if n > 4; s * 2 } }
t("inject next") { L[0].inject(1) { |s, x| next s if x.odd?; break s if x > 9; s * x } }
t("inject first") { L[0].inject { |s, x| break [s, x] if x > 9; s * x } }
t("inject first pair") { L[0].inject { |s, (a, b)| break [s, a, b] if a > 7; s + a } }
t("inject array") { L[0].reduce([]) { |s, x| break s if x > 8; s + [x] } }
t("inject hash") { L[0].reduce({}) { |s, x| break s if x > 8; s[x] = x.to_s; s } }
t("inject float") { L[0].reduce(0.5) { |s, x| break s if x > 8; s + x } }
t("slice opt") { L[0].each_slice(2) { |a, b = 9, c = 7| break [a, b, c] if a > 7 } }
t("slice splat") { L[0].each_slice(3) { |a, (b, c), *d| break [a, b, c, d] if a > 7 } }
t("slice numbered") { L[0].each_slice(2) { break [_1, _2] if _1 > 7 } }
t("slice it") { L[0].each_slice(2) { break it if it[0] > 7 } }
t("cons rest") { L[0].each_cons(3) { |*a| break a if a[0][0] > 7 } }
t("sort_by it") { L[0].sort_by { break it if it > 8; it } }
t("sort_by change") { r = []; L[0].sort_by { |x| r << x; break r if x > 8; "a" } }
t("sort_by pair") { L[0].sort_by { |a, b| break [a, b] if a > 8; a } }
t("stop") { L[0].each_slice(2) { |a| raise StopIteration, a.to_s if a[0] > 8 } }
t("string size") { L[0].each_slice("2") { |a| break a } }
t("negative") { L[0].each_cons(-1) { |a| break a } }
def ret(x) = x.each_slice(2) { |a| return a if a[0] > 8 }
t("return") { ret(L[0]) }
def run(x) = x.each_cons(2) { |a| break yield(a) if a[0] > 8 }
t("yield") { run(L[0]) { |a| a.sum } }
blk = proc { |s, x| x > 8 ? throw(:done, s) : s + x }
t("proc") { catch(:done) { L[0].inject(0, &blk) } }
t("one slice") { r = []; L[0].each_slice(2) { |a| r << a; break r if a[0] > 4 } }
t("one slice two") { L[0].each_slice(2) { |a, b| break [a, b] if a > 4 } }
t("one slice rest") { B.v.each_slice(3) { |a, *b| break [a, b] if a > 4 } }
t("one slice next") { n = 0; B.v.each_slice(3) { |a| n += 1; next if n < 3; break [n, a] } }
t("one slice zero") { L[0].each_slice(0) { |a| break a } }
t("one cons") { r = []; L[0].each_cons(2) { |a| r << a; break r if a[0] > 2 } }
t("one cons two") { B.v.each_cons(2) { |a, b| break [a, b] if a > 4 } }
t("one cons zero") { L[0].each_cons(0) { |a| break a } }
t("one inject seed") { L[0].inject(10) { |s, x| break s if x > 4; s + x } }
t("one inject") { L[0].inject { |s, x| break s if x > 4; s + x } }
t("one reduce str") { B.v.reduce("") { |s, x| break s if x > 6; s + x.to_s } }

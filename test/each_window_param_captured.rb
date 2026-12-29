# A window each_slice or each_cons gives its block, kept by a block inside it
# that a method of the program's own runs, or set to something else there.
class Each
  include Enumerable
  def each = (yield 1; yield 2; yield 3)
end
L = [[5, 6, 7], "z", Each.new, { a: 1, b: 2 }, 1..3]
def t(name) = puts("#{name}: #{yield.inspect}")
t("slice") { r = []; L[0].each_slice(2) { |a| L[2].each_slice(2) { |b| r << [a, b] } }; r }
t("cons") { r = []; L[0].each_cons(2) { |a| L[2].each_cons(2) { |b| r << [a, b] } }; r }
t("hash") { r = []; L[3].each_slice(1) { |a| L[2].each_slice(2) { |b| r << [a, b] } }; r }
t("range") { r = []; L[4].each_cons(2) { |a| L[2].each_slice(3) { |b| r << [a, b] } }; r }
t("object") { r = []; L[2].each_cons(2) { |a| L[0].each_slice(2) { |b| r << [a, b] } }; r }
t("array methods") { r = []; L[0].each_slice(2) { |a| L[2].each_cons(3) { |b| r << a.sum + b.sum << a.size << a[0] } }; r }
t("changed inside") { r = []; L[0].each_cons(2) { |a| L[2].each_slice(2) { |b| a << b.size }; r << a }; r }
t("set inside") { r = []; L[0].each_slice(2) { |a| L[2].each_slice(2) { |b| a += b }; r << a }; r }
t("set to nil") { r = []; [1, 2, 3].each_cons(2) { |a| L[2].each_slice(2) { |b| r << [a, b] }; a = nil; r << a }; r }
t("typed slice") { r = []; [1, 2, 3].each_slice(2) { |a| L[2].each_slice(2) { |b| r << [a, b] }; a = 4; r << a }; r }
t("strings") { r = []; %w[x y z].each_cons(2) { |a| L[2].each_slice(2) { |b| r << [a, b] }; a = nil }; r }
t("floats") { r = []; [1.5, 2.5, 3.5].each_cons(2) { |a| L[2].each_slice(2) { |b| r << [a, b] }; a = nil }; r }
t("kept") { fs = []; L[0].each_cons(2) { |a| L[2].each_slice(3) { |b| fs << proc { a + b } } }; fs.map(&:call) }
t("three deep") { r = []; L[0].each_slice(2) { |a| L[2].each_slice(2) { |b| L[2].each_cons(3) { |d| r << [a, b, d] } } }; r }

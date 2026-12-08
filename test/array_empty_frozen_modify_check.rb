# A frozen Array raises FrozenError from a mutating method even when it is
# empty, or when the call would change nothing: CRuby's modify check runs
# before the method looks at the elements.
def t(n)
  yield
  puts "#{n}: no raise"
rescue FrozenError => e
  puts "#{n}: #{e.message}"
end

def ea; [].freeze; end
def ia; [1, 2, 3].freeze; end
def eia; a = [1]; a.pop; a.freeze; end
def efa; a = [1.5]; a.pop; a.freeze; end
def esa; a = ["s"]; a.pop; a.freeze; end

t("pop") { ea.pop }
t("shift") { ea.shift }
t("int pop") { eia.pop }
t("int shift") { eia.shift }
t("float pop") { efa.pop }
t("float shift") { efa.shift }
t("str pop") { esa.pop }
t("str shift") { esa.shift }
t("map!") { ea.map! {} }
t("int map!") { eia.map! { |x| x + 1 } }
t("collect!") { esa.collect! { |s| s + "!" } }
t("sort_by!") { ea.sort_by! {} }
t("int sort_by!") { eia.sort_by! { |x| -x } }
t("fill") { ea.fill(1) }
t("int fill") { eia.fill(0) }
t("str fill") { esa.fill("x") }
t("fill span") { ia.fill(9, 3) }

ran = 0
t("sort_by! block") { ia.sort_by! { |x| ran += 1; x } }
t("map! block") { ia.map! { |x| ran += 1; x } }
puts ran

a = []
p a.pop, a.shift
a.map! { 1 }
a.sort_by! { 1 }
a.fill(2)
p a
b = [3, 1, 2]
b.sort_by! { |x| x }
b.map! { |x| x * 2 }
b.fill(7, 2)
p b

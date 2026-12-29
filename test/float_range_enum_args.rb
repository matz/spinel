# each_slice, each_cons and cycle of a Float Range with an argument and no
# block: the Enumerator is made, and raises only once it is walked or sized.
def t(name)
  puts "#{name}: #{yield.inspect}"
rescue TypeError, ArgumentError => e
  puts "#{name}: #{e.class}: #{e.message}"
end
r = 1.5..3
b = [r, 1][0]
t("each_slice") { (1.5..3).each_slice(2) }
t("each_cons") { (1.5..3.0).each_cons(2) }
t("cycle") { (1.5..3).cycle(2) }
t("cycle nil") { (1.5..3).cycle(nil) }
t("cycle alone") { (1.5..3).cycle }
t("excluded end") { (1.5...3).each_slice(2) }
t("endless") { (1.5..).each_slice(2) }
t("local") { [r.each_slice(2), r.each_cons(3), r.cycle(1)] }
t("class") { r.each_slice(2).class }
t("next") { r.each_slice(2).next }
t("size") { r.each_slice(2).size }
t("cons size") { r.each_cons(2).size }
t("cycle size") { r.cycle(2).size }
t("cycle next") { r.cycle(2).next }
t("to_a") { r.each_cons(2).to_a }
t("each") { r.each_slice(2).each { |x| p x } }
t("map") { r.each_slice(2).map { |x| x } }
t("slice 0") { r.each_slice(0) }
t("cons 0") { r.each_cons(0) }
t("slice -1") { r.each_slice(-1) }
t("slice String") { r.each_slice("a") }
t("slice Float") { r.each_slice(2.7) }
t("slice block") { r.each_slice(2) { } }
t("cons block") { r.each_cons(2) { } }
t("cycle block") { r.cycle(2) { } }
t("any kind") { [b.each_slice(2), b.each_cons(2), b.cycle(2), b.cycle(nil), b.cycle] }
t("any kind next") { b.each_slice(2).next }
t("any kind cycle next") { b.cycle(2).next }
t("any kind size") { b.each_cons(2).size }
t("any kind slice 0") { b.each_slice(0) }
t("any kind cons 0") { b.each_cons(0) }
t("any kind block") { b.each_cons(2) { } }
t("any kind slice block") { b.each_slice(2) { } }
t("Integer begin") { [(1..3.5).each_slice(2).to_a, (1..3).each_cons(2), (1..2).cycle(2).to_a] }

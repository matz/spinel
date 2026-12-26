# A blockless cycle takes nil for no count, and a Hash's endless one reads the Hash when it is walked
def t(n)
  puts "#{n}: #{yield.inspect}"
rescue => e
  puts "#{n}: #{e.class}: #{e.message}"
end
h = {a: 1, b: 2}
t("nil") { h.cycle(nil).first(3) }
t("nil inspect") { h.cycle(nil) }
t("none inspect") { h.cycle }
t("nil size") { h.cycle(nil).size }
t("none size") { h.cycle.size }
t("empty size") { {}.cycle.size }
t("empty nil") { {}.cycle(nil).to_a }
t("empty none") { {}.cycle.to_a }
n = ARGV.empty? ? nil : 2
t("nil variable") { h.cycle(n).first(3) }
n = ARGV.empty? ? 2 : nil
t("count variable") { h.cycle(n).to_a }
t("block nil") { r = []; h.cycle(nil) { |k, v| r << k; break r if r.size == 3 } }
t("array nil") { [1, 2].cycle(nil).first(3) }
e = h.cycle
h[:c] = 3
t("added") { e.first(4) }
t("added size") { e.size }
t("next") { [e.next, e.next, e.next, e.next] }
h.delete(:a)
t("next goes on") { [e.next, e.next, e.next] }
t("fresh walk") { e.first(3) }
e.rewind
t("rewound") { [e.next, e.next, e.next] }
b = [{a: 1}, 2].first
t("boxed") { b.cycle.first(2) }
t("boxed nil") { b.cycle(nil).first(2) }
t("lazy") { h.cycle.lazy.map { |k, v| v }.first(3) }
t("with_index") { h.cycle.with_index.first(3) }
t("array nil inspect") { [1, 2].cycle(nil) }
t("array nil size") { [1, 2].cycle(nil).size }
z = ARGV.empty? ? nil : 2
t("array nil variable") { [1, 2].cycle(z).first(3) }
t("float array nil") { [1.5].cycle(z).first(2) }
t("range nil") { (1..2).cycle(nil).first(3) }
t("range nil variable") { (1..2).cycle(z) }
t("mixed array") { [1, "a"].cycle(z).first(3) }
t("float count") { h.cycle(1.9).to_a }
t("string count") { h.cycle("a").to_a }
t("enumerator nil") { h.each.cycle(nil).first(3) }
t("struct nil") { Struct.new(:a).new(1).cycle(nil).first(2) }
t("range block nil") { r = []; (1..2).cycle(z) { |x| r << x; break r if r.size == 3 } }
t("range size") { (1..2).cycle(nil).size }
t("string range nil") { ("a".."b").cycle(nil).first(3) }
t("hash block variable") { r = []; h.cycle(z) { |k, v| r << k; break r if r.size == 3 } }
t("empty each") { {}.cycle(nil).each { |x| p x } }

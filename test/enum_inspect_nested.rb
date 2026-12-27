def s(n) = puts("#{n}: #{yield.inspect.gsub(/0x\h+/, "XX")}")
r = (1..).reverse_each
s("rev") { r }
s("slice") { r.each_slice(2) }
s("cons") { r.each_cons(2) }
s("wi") { r.with_index }
s("wi1") { r.with_index(1) }
s("ewi") { r.each_with_index }
s("map") { r.map }
s("deep") { r.each_slice(2).with_index(1) }
s("str") { ("a"..).reverse_each.each_slice(2) }
s("beginless") { (..5).reverse_each.each_slice(2) }
s("bounded") { (1..3).reverse_each.each_slice(2) }
s("endless each") { (1..).each.each_slice(2) }
s("endless slice") { (1..).each_slice(2) }
s("endless slice wi") { (1..).each_slice(2).with_index }
s("str each") { ("a"..).each.each_slice(2) }
g = Enumerator.new { |y| y << 1 }
s("gen") { g }
s("gen slice") { g.each_slice(2) }
s("gen cons") { g.each_cons(2) }
s("gen wi") { g.with_index }
s("gen wi2") { g.with_index(2) }
s("gen ewi") { g.each_with_index }
s("gen map") { g.map }
s("gen select") { g.select }
s("gen ee") { g.each_entry }
s("gen cycle") { g.cycle }
s("gen deep") { g.each_slice(2).with_index }
s("times") { 3.times.each_slice(2) }
s("upto") { 1.upto(Float::INFINITY).each_slice(2) }
s("step") { 1.step.each_slice(2) }
s("cycle") { [1].cycle.each_slice(2) }
s("chars") { "ab".each_char.each_slice(2) }
[g, r, [1].each].each { |e| s("poly") { e.each_slice(2) }; s("poly wi") { e.with_index(1) } }
p (1..).each
p (1..).each.each_slice(2)
r = (1..)
p r.each
p r.each_entry
p r.each.with_index
p r.each_with_index
p r.each_slice(3)
p r.map
p r.step(2)
g = Enumerator.new { |y| y << 1; y << 2 }
puts g.cycle.with_index(1).inspect.gsub(/0x\h+/, "XX")
p ("a"..).each
p ("a"..).each_slice(2)
p ("a"..).each_with_index
e = [1, 2, 3].each_slice(2).with_index
p e, e.to_a, e.each { }
f = g.each_slice(2)
p f.to_a, f.size, f.next
p r.each_slice(2).first(2), r.each_slice(2).size
p File.open(__FILE__).each_line.with_index(1).inspect.sub(/#<File:.*?>/, "F")
h = { a: 1 }.each
p h.with_index, h.each_with_index, h.each_slice(1)
p (1..3).each_with_index, (1..3).each.with_index(2), (1..3).each_slice(2)
p "ab".each_char.with_index, "ab".each_char.each_slice(2)
p 3.times.with_index, 1.upto(3).with_index(1), 1.step(9, 3).with_index
[(1..), "a"..].each { |q| p q.each_with_index, q.each_slice(2), q.each }
i = (1..Float::INFINITY)
p i.each, i.each.first(2), (1..Float::INFINITY).each, (1..Float::INFINITY).each.first(2), (1..Float::INFINITY).each.each_slice(2)
p ("a".."c").each_slice(2), ("a".."c").each_cons(2).to_a, ("a".."c").each_with_index
["a".."c", (1..3)].each { |q| p q.each_with_index, q.each_slice(2), q.each_with_index.to_a, q.each_with_index.size }

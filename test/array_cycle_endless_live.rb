# The Enumerator of a blockless cycle with no count reads the Array as it is
# walked, each round as long as the Array is by then.
def t(n)
  puts "#{n}: #{yield.inspect}"
rescue => e
  puts "#{n}: #{e.class}: #{e.message}"
end
t("first") { a = [1, 2]; en = a.cycle; a << 3; en.first(5) }
t("next") { a = [1, 2]; en = a.cycle; x = en.next; a << 3; [x, en.next, en.next, en.next] }
t("rewind") { a = [1, 2]; en = a.cycle; en.next; en.next; en.rewind; a.unshift(0); [en.next, en.peek] }
t("emptied") { a = [1, 2]; en = a.cycle; a.clear; en.to_a }
t("emptied while walked") { a = [1, 2]; n = 0; a.cycle.each { |x| n += x; a.clear if n > 5 }; n }
t("grown while walked") { a = [1]; r = []; a.cycle.each { |x| r << x; a << x + 1 if a.size < 3; break r if r.size == 7 } }
t("filled") { a = []; en = a.cycle; a << :x; en.first(2) }
t("size") { a = [1]; en = a.cycle; s = en.size; a.clear; [s, en.size] }
t("inspect") { a = [1]; en = a.cycle; a << 2; en.inspect }
t("strings") { a = ["x"]; en = a.cycle; a << "y"; en.take(3) }
t("floats") { a = [1.5]; en = a.cycle; a << 2.5; en.take(3) }
t("with_index") { a = [1, 2]; en = a.cycle; a << 3; en.with_index.first(4) }
t("each_with_index") { a = [1, 2]; en = a.cycle; a << 3; en.each_with_index.first(4) }
t("each_slice") { a = [1, 2]; en = a.cycle; a << 3; en.each_slice(2).first(3) }
t("take_while") { a = [1, 2]; en = a.cycle; a << 3; en.take_while { |x| x < 3 } }
t("lazy") { a = [1, 2]; en = a.cycle; a << 3; en.lazy.map { |x| x * 2 }.first(4) }
t("zip") { a = [1, 2]; en = a.cycle; a << 3; [7, 8, 9, 10].zip(en) }
t("find") { a = [1, 2]; en = a.cycle; a << 3; en.find { |x| x > 2 } }
t("boxed") { v = [[1, 2], "s"].first; en = v.cycle; v << 3; en.first(4) }
t("dup") { a = [1, 2]; en = a.cycle; d = en.dup; a << 3; d.first(4) }
class Ring
  def initialize = @a = [1]
  def add(x) = @a << x
  def each = @a.cycle
end
t("ivar") { r = Ring.new; e = r.each; r.add(5); e.first(3) }

# A block that leaves on every path hands the method no value to test: it compiles, and leaves
def t(n)
  r = yield
  puts "#{n}: #{r.inspect}"
rescue => e
  puts "#{n}: #{e.class}: #{e.message}"
end
A = [3, 1, 2]
class Own
  include Enumerable
  def each
    yield 3
    yield 1
    yield 2
  end
end
O = Own.new

t("find throw") { catch(:z) { A.find { throw :z, 9 } } }
t("find ternary") { A.find { |x| x == 1 ? (break x) : raise("q#{x}") } }
t("find ensure") { catch(:z) { A.find { |x| begin; throw :z, x; ensure; puts "e#{x}"; end } } }
t("find mixed") { A.find { |x| if x == 3 then break :three else raise "no" end } }
t("find unless") { A.find { |x| unless x == 3 then raise "no" else break :three end } }
t("find elsif") { A.find { |x| if x == 9 then raise "a" elsif x == 3 then break 33 else raise "b" end } }
t("find no else") { A.find { |x| if x == 1 then break :one end } }
t("find next") { A.find { |x| next true if x == 1; raise "at #{x}" if x == 2; next false if x == 3; throw :z } }
t("any?") { catch(:z) { A.any? { throw :z, 1 } } }
t("all?") { catch(:z) { A.all? { throw :z, 2 } } }
t("none?") { catch(:z) { A.none? { throw :z, 3 } } }
t("one?") { catch(:z) { A.one? { throw :z, 4 } } }
t("take_while") { catch(:z) { A.take_while { throw :z, 5 } } }
t("partition") { catch(:z) { A.partition { throw :z, 6 } } }
t("count") { catch(:z) { A.count { throw :z, 7 } } }
t("find_index") { catch(:z) { A.find_index { throw :z, 8 } } }
t("sort_by") { catch(:z) { A.sort_by { throw :z, 9 } } }
t("delete_if") { catch(:z) { A.dup.delete_if { throw :z, 10 } } }
t("chunk_while") { catch(:z) { A.chunk_while { |a, b| throw :z, a + b }.to_a } }
t("slice_when") { A.slice_when { |a, b| if a == 3 then raise "s#{b}" else raise "t" end }.to_a }
t("own any?") { catch(:z) { O.any? { |x| throw :z, x } } }
t("own select") { O.select { |x| x == 1 ? (break x) : raise("o#{x}") } }
t("own count") { catch(:z) { O.count { |x| begin; throw :z, x; ensure; puts "o#{x}"; end } } }
def early = A.slice_when { |a, b| return a - b }.to_a
def gone = A.dup.delete_if { |x| return x }
t("return") { [early, gone] }
B = [[3, 1, 2], 1, nil].first   # a receiver known at run time
t("boxed bsearch") { catch(:z) { B.bsearch { throw :z, 11 } } }
t("boxed bsearch break") { B.bsearch { |x| x == 1 ? (break x) : raise("q") } }
t("map") { A.map { |x| x == 3 ? (break x) : raise("q") } }
t("map raise") { A.map { |x| if x == 1 then break x else raise "m#{x}" end } }
t("to_h") { A.to_h { |x| x == 1 ? (break x) : raise("h#{x}") } }
def last = B.rindex { |x| return x }
t("boxed rindex") { last }

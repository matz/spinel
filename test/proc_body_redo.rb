# A redo in the body of a proc or lambda runs the body again with the
# parameters as they are, in tail position and through an ensure too.
require "stringio"   # (with it the IO's walk below takes its block as a proc)
n = 0
p proc { |x| n += 1; redo if n == 1; [x, n] }.call(5)
l = ->(x, y = 2) { n += 1; redo if n < 5; [x, y, n] }
p l.call(1), l.(3, 4)
p proc { |(a, b), *c| a += 1; n += 1; redo if n < 9; [a, b, c, n] }.call([1, 2], 3)
p proc { n += 1; begin; redo if n < 12; n; ensure; print "e " end }.call
p proc { |x| t = (t || 0) + 1; n += 1; redo if n < 15; t }.call(1)
p proc { |x| n += 1; if n < 20 then redo else n end }.call(0)
p proc { |x| n += 1; n > 22 || redo }.call(0)
q = proc { |x| [1, 2].each { |v| n += 1; redo if n == 25; print v, " " }; n += 1; redo if n < 30; x }
p q.call(9)
->((a, b)) { a += 1; redo if a < 3; p a; nil }.call([1, 2])
->((a, *b), c) { b << c; redo if b.size < 4; puts b.size }.call([1, 2], 3)

PATH = "proc_body_redo.#{Process.pid}.txt"
File.binwrite(PATH, "a\nb\n")
begin
  File.open(PATH) { |f| n = 0; f.each_line.with_index { |v, i| n += 1; redo if n == 1; p [v, i, n, f.lineno] } }
  File.open(PATH) { |f| n = 0; p f.each_line.map { |v| n += 1; n == 1 ? redo : [v, n] } }
ensure
  File.delete(PATH)
end

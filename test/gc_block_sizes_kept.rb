# Blocks of many sizes, made before and after their size gets a class of its own, keep what they hold through collections.
A = Struct.new(:a)
B = Struct.new(:a, :b, :c)
C = Struct.new(:a, :b, :c, :d, :e, :f, :g)
D = Struct.new(:a, :b, :c, :d, :e, :f, :g, :h, :i, :j, :k, :l)

def text(n) = (97 + n % 26).chr * n

few = (1..130).map { |i| text(i * 15) }
arrays = (1..60).map { |i| Array.new(i) { |j| i * j } }
GC.start

kept = []
2000.times do |i|
  kept << A.new(i) << B.new(i, i + 1, i + 2)
  kept << C.new(i, 0, 0, 0, 0, 0, i) if i % 3 == 0
  kept << D.new(i, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, i) if i % 5 == 0
  few << text(i % 1900 + 1) if i % 4 == 0
  arrays[i % 60] << i
end
GC.start

p kept.size, kept.sum { |s| s.a }
p(kept.all? { |s| s.is_a?(A) || (s.is_a?(B) ? s.c == s.a + 2 : s.to_a.last == s.a) })
p few.size, few.sum { |s| s.size }
p(few.all? { |s| s.count(s[0]) == s.size })
p arrays.sum { |a| a.size }, arrays.sum { |a| a.sum }

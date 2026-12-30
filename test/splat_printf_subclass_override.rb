# printf with a splat in a method, where a subclass defines printf: a call on an instance of the subclass runs its
# method, with the arguments as given, and one on another object Kernel's.
class C
  def out(*a) = printf("%s-%s\n", *a)
  def all(a) = printf(*a)
  def each_of(rows) = rows.each { |r| printf("<%s,%s>\n", *r) }
  def self.out(*a) = printf("%s+%s\n", *a)
end

class D < C
  def printf(f, *a) = p([f, a])
  def self.printf(f, *a) = p([:class, f, a])
end

class E < D
end

class F < C
end

[C, D, E, F].each do |k|
  p k
  k.new.out(:a, 1)
  k.new.all(["%d|%s\n", 3, "x"])
  k.new.each_of([[1, 2], [3, "4"]])
end
C.new.all([])
C.out(1, 2)
D.out(1, 2)
E.out(3, 4)
F.out(5, 6)

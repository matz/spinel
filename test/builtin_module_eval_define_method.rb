# A block given to class_eval or module_eval on a builtin class or module,
# and a define_method on one (called by name or sent), define methods
# there, as a reopening of it does.
Enumerable.module_eval do
  def doubled = self.map { |x| x * 2 }
end
p [1, 2].doubled, (1..3).doubled

Comparable.module_eval do
  def cmp_tag = :cmp
end
p 1.cmp_tag, "a".cmp_tag

String.class_eval do
  def shout = self.upcase + "!"
end
p "hi".shout

Integer.class_eval do
  def half = self / 2
end
p 9.half

Kernel.module_eval do
  def kern_tag = :kern
end
p kern_tag, 3.kern_tag

Kernel.send(:define_method, :kd) { |a, b = 2| a + b }
p kd(1), 5.kd(1, 1)

Kernel.define_method(:ke) { :ke }
p ke

Comparable.send(:define_method, :between_ten?) { between?(0, 10) }
p 5.between_ten?, 50.between_ten?

Enumerable.define_method(:total) { self.sum }
p [1, 2, 3].total

module Enumerable
  define_method(:firsts) { |n = 1| self.first(n) }
end
p [4, 5, 6].firsts(2), (1..9).firsts

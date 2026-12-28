# class_exec and module_exec given a splat on a class or module named by its
# constant: each element is an argument of the block, self the class.
class Q
  LIM = 3
  @n = 5
  def self.hi(x) = "hi #{x}"
  class << self; attr_reader :n; end
end
module M; def self.k = :mk; end
def a(*args) = Q.class_exec(*args) { |x| [self, x] }
def b(*args) = Q.class_exec(*args) { |x, y = 2| [hi(x), y, @n] }
def d(*args) = M.class_exec(0, *args) { |x, *r| [k, x, r] }
p a(1), a([1, 2]), a
p b(1), b(1, 4), b([7, 8])
p d(1, 2), d
def e(*args) = Q.class_exec(*args) { |x| @n = x; n }
p e(9), Q.n
def mo(*args) = M.module_exec(*args) { |x, y| [name, x, y] }
p mo(1), mo([1, 2]), mo

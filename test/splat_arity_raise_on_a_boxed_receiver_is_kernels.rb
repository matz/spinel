# The ArgumentError of a count no arm of a splat's dispatch takes, on a
# receiver boxed in a method that self may be anything in: the raise the
# compiler writes per class is Kernel's, which a program's own `raise`
# (a private method of Object) does not answer.
class Object
  private def raise(*a) = :program_raise
end
def fold(*r) = r[0].inject(*r[1..])
def take_first(*r) = r[0].first(*r[1..])
xs = [[1, 2, 3], {a: 1}, 1..3]
p fold(xs[0], :+)
p((fold(xs[0], 1, 2, 3) rescue $!.class))
p take_first(xs[0], 2)
p((take_first(xs[0], 1, 2) rescue $!.message))
p((take_first(xs[2], 1, 2) rescue $!.message))

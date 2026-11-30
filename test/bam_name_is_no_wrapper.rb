# A program's own method, or a parameter, named like a builtin's Method
# wrapper (`__bam_x`, `__bam_r`, `__bam_a`) is an ordinary method: its
# Method#arity, #parameters and call are its own, beside the Methods of
# builtins and of Kernel functions, which are wrappers.
class K
  def __bam_y(a, *b) = [a, b]
  def __bam_z(x, y) = x + y
  def run(__bam_r, __bam_a = 1, *__bam_a1) = [__bam_r, __bam_a, __bam_a1]
end

def __bam_top(a, b = 1, *c, k:) = [a, b, c, k]
def __bam_f(__bam_r, __bam_a) = __bam_r - __bam_a

k = K.new
p k.method(:__bam_y).arity
p k.method(:__bam_y).parameters
p k.method(:__bam_y).call(1, 2, 3)
p k.method(:__bam_y).owner
p k.method(:__bam_y).name
p k.method(:__bam_z).arity
p k.method(:__bam_z).call(3, 4)
p k.method(:__bam_z).to_proc.call(5, 6)
p((k.method(:__bam_z).call(1) rescue $!.class))
p((k.method(:__bam_z).call(1, 2, 3) rescue $!.class))
p K.instance_method(:__bam_y).arity
p k.method(:run).arity
p k.method(:run).parameters
p k.run(1)
p k.run(1, 2, 3, 4)
p method(:__bam_top).arity
p method(:__bam_top).parameters
p method(:__bam_top).call(1, k: 2)
p method(:__bam_f).arity
p method(:__bam_f).call(9, 4)
p((method(:__bam_f).call rescue $!.class))
p((method(:__bam_f).call(1, 2, 3) rescue $!.class))
p [[8, 3]].map { |a, b| __bam_f(a, b) }
p k.send(:__bam_y, 1)
p k.respond_to?(:__bam_y)

# the Methods of builtins and of Kernel functions beside them
p 5.method(:+).arity
p 5.method(:+).call(3)
p((5.method(:+).call rescue $!.class))
p [3, 1, 2].method(:sort).call
p "ab".method(:upcase).arity
p "ab".method(:center).arity
p method(:puts).arity
p method(:Integer).call("42")
p method(:Integer).arity
p [5, 6].map(&10.method(:+))
p 5.method(:+).owner
p 5.method(:+).name

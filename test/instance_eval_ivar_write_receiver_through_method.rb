# instance_eval / instance_exec writing an ivar, on a receiver of several classes passed through a method that
# answers its argument: the block runs on each class the receiver can be.
def emi_id(v) = v
emi_id("emi") if ARGV.size > 99
emi_id(nil) if ARGV.size > 99
emi_id(1) if ARGV.size > 99
class A; def w = @w; end
class B; attr_reader :w; end
class Poke
  def mark(st) = emi_id(st).instance_eval { @w = 1 }
  def bump(st, n) = emi_id(st).instance_exec(n) { |k| @w = (@w || 0) + k }
end
a = A.new
b = B.new
p [a, b].map { |r| Poke.new.mark(r) }
p [a, b].map { |r| Poke.new.bump(r, 5) }
p a.w, b.w, a.instance_variables

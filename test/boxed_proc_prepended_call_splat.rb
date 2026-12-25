# A splat into `call` on a boxed value runs a prepended module's `call`, and
# its super runs the block with the arguments that method passes on.
module Wrap
  def call(a, b = 9) = [:mod, a, b, super(a)]
end
Proc.prepend(Wrap)
class Other
  def call(*a) = [:other, a]
end
def go(v, args) = v.call(*args)
p go(proc { |x| x }, [1])
p go(lambda { |x| x }, [2, 3])
p go(proc { |x| x }.curry, [4])
p go(Other.new, [5])
begin
  go(proc { |x| x }, [1, 2, 3])
rescue ArgumentError => e
  puts e.message
end

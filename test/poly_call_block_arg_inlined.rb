# A `&b` block argument to `call` on a value that may be a Proc or a
# program class with its own `call`, in a method inlined at a call site
# that passes a proc: the Proc receives the block.

class Svc
  def call(v) = v
end

def lk(pr, a, &b) = pr.call(a, &b)
def lks(pr, *a, &b) = pr.call(*a, &b)

blk = proc { |x| x * 3 }
p lk(proc { |a, &b| [a, b.call(9)] }, 1, &blk)
p lk(Svc.new, 1)
p lks(proc { |a, c, &b| [a, c, b.call(2)] }, 1, 2, &blk)
p lks(Svc.new, 4)
p lk(proc { |a, &b| [a, b] }, 5)

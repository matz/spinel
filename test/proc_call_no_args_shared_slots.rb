# A call with no arguments hands the callee one shared, read-only array of
# zero slots (SP_PROC_NOARGS) instead of a 16-slot array in the caller's
# frame. A callee reads a parameter it was not given as nil there, a
# default is still evaluated, and nothing writes into the shared slots.

def run(blk) = blk.call
def run2(blk) = [blk.call, blk.()]
def via_yield = yield
def fwd(&b) = b.call
def kw_only(&b) = b.call(k: 7)

two = proc { |a, b| [a, b] }
p run(two), run2(two)
p run(lambda { |a = 3, b = (a * 2)| [a, b] })
p run(proc { |*rest, **kw| [rest, kw] })
p via_yield { |x, y| [x, y] }
p fwd { |x| x.nil? }
p kw_only { |k: 0| k }

class Box
  def initialize(v) = @v = v
  def value = @v
end
m = Box.new(5).method(:value)
p run(m.to_proc)

# a callee that rebinds its parameters leaves the next call's slots zero
mutate = proc { |a, b| a = 1; b = 2; [a, b] }
p run(mutate), run(two)

acc = []
3.times { acc << run(proc { |z| z }) }
p acc

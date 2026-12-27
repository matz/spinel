# A redefined Proc#call answers on every path that sends `call`: a block
# parameter, `&:call`, and a boxed value. `yield` does not send it.
class Proc
  def call(*a) = "mine #{a.inspect}"
end

def block_param(&blk) = blk.call
def block_param_arg(&blk) = blk.call(2)
def block_param_dot(&blk) = blk.(3)
def yielding = yield

f = proc { 1 }
p f.call
p f.()
p block_param { 1 }
p block_param_arg { 1 }
p block_param_dot { 1 }
p block_param(&f)
p yielding(&f)
p [f].map(&:call)
p [proc { 2 }, lambda { 3 }].map(&:call)
boxed = [f, 2][0]
p boxed.call
p boxed.call(4)
m = 2.method(:to_s)
p [f, m][1].call

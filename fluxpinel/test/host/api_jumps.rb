# A jump that ends a run of Fluxpinel for the kernel (FxKernel.jump_* of
# test/kernel/app.rb): a Proc or a block of this file returns from its
# method or breaks from its call, and the frames of the kernel are between
# the two. The jump ends those frames: the kernel runs its ensure and not
# the line after the call, and the method of this file answers. A `next`
# ends the Proc only, and the kernel goes on. Only make test-host runs
# this file.

def by_eval_with
  FxKernel.jump_eval_with(proc { return 5 })
  6
end
p by_eval_with

def by_call
  FxKernel.jump_call(proc { return 7 })
  8
end
p by_call

def by_eval
  $jump = proc { return 3 }
  FxKernel.jump_eval("$jump.call")
  4
end
p by_eval

def by_next
  FxKernel.jump_eval_with(proc { next 9 })
  10
end
p by_next

# a break of a Proc has no call to end, as in CRuby
p (begin; FxKernel.jump_call(proc { break 1 }); rescue LocalJumpError => e; e.class; end)

# the block of the call
def by_block
  FxKernel.jump_block { |x| return x + 1 }
  0
end
p by_block
p FxKernel.jump_block { |x| break x + 5 }

def by_each
  FxKernel.jump_each { |x| return x + 10 }
  0
end
p by_each
p FxKernel.jump_each { |x| break x + 20 }

# a jump from a loop, many times, and through two calls of the kernel
def in_loop
  n = 0
  200.times { |i| n += (FxKernel.jump_block { |x| break x + i }) }
  n
end
p in_loop

def nested
  FxKernel.jump_block { |x| FxKernel.jump_call(proc { return x + 40 }) }
  0
end
p nested

# an ensure of the kernel ends the jump: the next break of a block is its
# own jump
def ensure_return = [FxKernel.jump_ensure_return(proc { return 5 }), 6]
p ensure_return
p FxKernel.yield_one { |x| break x + 1 }

# an ensure of the kernel runs a script with a break of its own, while the
# return is on its way
class Inner
  def inner = FxKernel.yield_one { |x| break x + 100 }
end
def ensure_script
  FxKernel.jump_ensure_script(proc { return 5 }, Inner.new)
  6
end
p ensure_script

# a throw out of a method of the kernel, more times than the runtime has
# break scopes
n = 0
3000.times { n += catch(:halt) { FxKernel.halt(1); 0 } }
p n

# the walker has no jump left: the next call runs to its end
p FxKernel.scoped("Object", "n + 1", 1)

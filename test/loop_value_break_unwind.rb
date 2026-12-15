# A break out of a block that the value of a loop yields to, with the
# StopIteration handler of the loop between the break and its scope: the
# handler passes the unwind on.
def ups(e)
  loop { yield(e.next) }
end
p ups([1, 2, 3, 4].each) { |x| break x * 10 if x > 2 }

def ups_proc(e, &b)
  loop { b.call(e.next) }
end
p ups_proc([1, 2, 3, 4].each) { |x| break x * 10 if x > 2 }

def outer(e, &b) = ups(e, &b)
p outer([1, 2].each) { |x| break :out if x > 1 }
# the loop ends at StopIteration as before
p ups([1, 2].each) { |x| x }

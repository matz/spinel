# A multiple assignment with a target that is a setter the program adds to
# Thread or Fiber (activesupport's IsolatedExecutionState.share_with:
# `old, context.state = context.state, copied`), on a Thread in a local, on
# Thread.current, and on a value that is a Thread or a Fiber. The targets'
# receivers run first, then the values, then the setters.
Thread.attr_accessor :state, :other
Fiber.attr_accessor :state
$log = []
def context(scope) = ($log << [:recv, scope]; scope.current)
def val(v) = ($log << [:val, v]; v)
old, context(Thread).state = context(Thread).state, val(:b)
p old, Thread.current.state, $log
t = Thread.current
old, t.state = t.state, :c
p old, t.state
old, Thread.current.state = Thread.current.state, :d
p old, Thread.current.state
r = (t.state, t.other = 1, 2)
p r, t.state, t.other
a, *t.other = 5, 6, 7
p a, t.other
old, context(Fiber).state = context(Fiber).state, :f
p old, Fiber.current.state

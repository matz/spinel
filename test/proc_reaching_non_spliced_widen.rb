# Block arguments whose proc literal reaches the call through a non-trivial
# path (a branch mixing a literal and a helper call, a begin block, a
# multi-write local, or a reassigned parameter) widen their required params
# to boxed values while straight-line single-literal aliases keep working.

def run(val)
  yield val
end

def make_proc
  ->(s) { s.downcase }
end

def run_reassigned(pr, flag)
  orig = ->(s) { s.upcase }
  pr = orig if flag
  run("Reassigned", &pr)
end

flag = ARGV.length == 0

# 1. Single literal mixed with a non-literal call in a conditional.
orig1 = ->(s) { s.upcase }
picked = flag ? orig1 : make_proc
p run("hello", &picked)

# 2. Same literal on both arms of a conditional.
orig2 = ->(s) { s.reverse }
both = flag ? orig2 : orig2
p run("abc", &both)

# 3. Literal produced by a begin..end sequence.
log = []
orig3 = ->(s) { s.capitalize }
seq = begin
  log << :seq
  orig3
end
p run("world", &seq)
p log

# 4. Parameter conditionally reassigned to a literal.
p run_reassigned(make_proc, true)
p run_reassigned(make_proc, false)

# 5. Straight-line single-literal alias into a builtin iterator.
inc = ->(x) { x + 1 }
alias_inc = inc
p [1, 2, 3].map(&alias_inc)

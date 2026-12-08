# Block arguments whose proc literal reaches the call through a non-trivial
# path (a branch mixing a literal and a helper call, a begin block, a
# logical-or fallback, a multi-write local, or a reassigned parameter) widen
# their required params to boxed values while straight-line single-literal
# aliases stay concretely typed.

def run(val)
  yield val
end

def make_proc
  ->(s) { s.downcase }
end

def maybe_proc(flag)
  flag ? nil : ->(s) { s.downcase }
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

# 5. Logical-or fallback with a literal on the right.
orig5 = ->(s) { s.upcase }
fallback = maybe_proc(flag) || orig5
p run("fallback", &fallback)

# 6. Multi-write local combining a helper call and a literal.
orig6 = ->(s) { s.upcase }
multi_w = make_proc
multi_w = orig6 if flag
p run("multi", &multi_w)

# 7. Straight-line single-literal aliases (local, parenthesized, inline)
#    into builtin iterators stay concretely typed (unboxed Integer params).
inc = ->(x) { x + 1 }
alias_inc = inc
paren_inc = (alias_inc)
p [1, 2, 3].map(&alias_inc)
p [1, 2, 3].map(&paren_inc)
p [1, 2, 3].map(&->(x) { x * 2 })

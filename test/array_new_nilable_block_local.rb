# A local that holds a Proc or nil, forwarded with `&` to Array.new, builds
# from the callable when it is one and with no block (all nil) when it is nil.

def from_ternary(flag, n)
  bb = flag ? proc { |i| -i } : nil
  Array.new(n, &bb)
end
p from_ternary(true, 3)
p from_ternary(false, 2)

def from_splat(flag, *args)
  sb = flag ? proc { |j| j * 10 } : nil
  Array.new(*args, &sb)
end
p from_splat(true, 3)
p from_splat(false, 2)
p from_splat(false)

def from_default(n, db = nil) = Array.new(n, &db)
p from_default(2)
p from_default(2, proc { |k| k + 5 })

def from_keyword(n, kb: nil) = Array.new(n, &kb)
p from_keyword(2)
p from_keyword(2, kb: proc { |w| w + 7 })

def neg_of(x) = -x
def from_method(flag, n)
  mb = flag ? method(:neg_of) : nil
  Array.new(n, &mb)
end
p from_method(true, 3)
p from_method(false, 1)

def from_lambda(flag, n)
  lb = flag ? ->(m) { m * m } : nil
  Array.new(n, &lb)
end
p from_lambda(true, 4)
p from_lambda(false, 2)

def nil_then_proc(flag, n)
  nb = nil
  nb = proc { |q| "s#{q}" } if flag
  Array.new(n, &nb)
end
p nil_then_proc(true, 2)
p nil_then_proc(false, 2)

def maybe_unset(flag, n)
  ub = proc { |r| r + 100 } if flag
  Array.new(n, &ub)
end
p maybe_unset(true, 2)
p maybe_unset(false, 2)

def modifier_if(flag, n)
  ib = (proc { |s| s - 1 } if flag)
  Array.new(n, &ib)
end
p modifier_if(true, 2)
p modifier_if(false, 3)

# an argument that sets the local runs before the `&` reads it
def arg_rebinds(flag, n)
  rb = flag ? proc { |t| t } : nil
  Array.new((rb = nil; n), &rb)
end
p arg_rebinds(true, 2)

def size_zero(flag)
  zb = flag ? proc { |u| raise "not called #{u}" } : nil
  Array.new(0, &zb)
end
p size_zero(true)
p size_zero(false)

# the Array iterators answer an Enumerator for a nil callable
def iterators(flag, a)
  xb = flag ? proc { |v| v * 2 } : nil
  [a.map(&xb).class, a.select(&xb).class, a.each(&xb).class]
end
p iterators(true, [1, 2])
p iterators(false, [1, 2])

# `&&=` and a multiple assignment store nil as a plain write does
def and_write(n)
  ab = proc { |i| i }
  ab &&= nil
  Array.new(n, &ab)
end
p and_write(2)

def multi_write(flag, n)
  wb, wc = (flag ? proc { |i| i * 3 } : nil), n
  Array.new(wc, &wb)
end
p multi_write(true, 2)
p multi_write(false, 2)

def multi_rewrite(n)
  yb = proc { |i| i }
  yb, yc = nil, n
  Array.new(yc, &yb)
end
p multi_rewrite(2)

# a long chain of copies of a local that may be nil
def copies(flag, n)
  c0 = flag ? proc { |i| i + 1 } : nil
  c1 = c0
  c2 = c1
  c3 = c2
  c4 = c3
  c5 = c4
  c6 = c5
  Array.new(n, &c6)
end
p copies(true, 2)
p copies(false, 2)

# a filter of a boxed receiver calls the local when it holds a Proc
def boxed_filter(flag)
  fa = [[1, 2, 3], 0][0]
  fb = flag ? proc { |x| x > 1 } : nil
  [fa.select(&fb), fa.reject(&fb), fa.filter_map(&fb)]
end
p boxed_filter(true)
p boxed_filter(false).map(&:class)

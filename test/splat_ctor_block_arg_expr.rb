# A splat whose length is known only at run time, into a builtin of fixed
# arity, with a `&expr` block argument: CRuby evaluates expr once, after the
# positional arguments and before the arity check, at every count.

def pick(blk)
  puts "pick"
  blk
end

def say(list)
  puts "args"
  list
end

def arity_error
  yield
rescue ArgumentError => e
  puts "#{e.class}: #{e.message}"
end

# a method's result as the block
def direct(blk, *args) = Array.new(*args, &pick(blk))

p direct(proc { |i| i * 10 }, 3)
p direct(proc { |j| j + 1 }, 2, :unused)
p direct(proc { |q| q })
arity_error { direct(proc { |r| r }, 1, 2, 3) }

# a sequence answering nil: no block, but its effect runs
def seq_nil(*args) = Array.new(*args, &(puts("block"); nil))

p seq_nil(2)
p seq_nil(2, :z)
p seq_nil
arity_error { seq_nil(1, 2, 3) }

# a splat that runs code goes ahead of the block expression
def ordered(blk, list) = Array.new(*say(list), &pick(blk))

p ordered(proc { |s| s * 2 }, [2])
arity_error { ordered(proc { |t| t }, [1, 2, 3]) }

# the block expression changes the splatted local after the splat read it
def grows(*args) = Array.new(*args, &(args << 9; nil))

p grows(2)

# Hash.new takes a capacity or a default, then the block
def hnew(blk, *args) = Hash.new(*args, &pick(blk))

h = hnew(proc { |_hh, key| key.to_s * 2 })
p h[:ab]
arity_error { hnew(proc { |_hh, key| key }, 1, 2) }

# a dynamic send
def sorted(blk, *args) = [3, 1, 2].public_send(:sort_by, *args, &pick(blk))

p sorted(proc { |x| -x })

# a block local that holds nil passes no block
def nil_local(*args)
  b = nil
  Array.new(*args, &b)
end

def nil_local_fixed(n)
  nb = nil
  Array.new(n, &nb)
end

p nil_local(2)
p nil_local(2, 0)
p nil_local_fixed(3)

# a Proc local, and a literal nil, as before
def proc_local(*args)
  pr = proc { |u| u * u }
  Array.new(*args, &pr)
end

def literal_nil(*args) = Array.new(*args, &nil)

p proc_local(4)
p literal_nil(2)

# the substitutions take the block at one argument, the pattern alone
def subst_all(blk, s, *a) = s.gsub(*a, &pick(blk))
def subst_one(blk, s, *a) = s.sub(*a, &pick(blk))

p subst_all(proc { |m| m.upcase }, "abcab", "b")
p subst_all(proc { |m| m.upcase }, "abcab", "b", "X")
arity_error { subst_all(proc { |m| m }, "ab") }
p subst_one(proc { |m| m * 2 }, "abc", "b")

# super into Array from a subclass
class Row < Array
  def initialize(blk, *a)
    super(*a, &pick(blk))
  end
end

p Row.new(proc { |i| i + 5 }, 2)

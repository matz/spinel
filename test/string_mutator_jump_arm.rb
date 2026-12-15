# A String mutator on a conditional whose other arm returns is not moved
# into the arms: the call would land on the return, which answers no
# value. The conditional is the receiver as written, and its return arm
# is a statement.
def f(c)
  s = +"a"
  (c ? s : (return "early")) << "x"
  s
end
p f(true), f(false)

def g(c)
  s = +"a"
  (c ? (return "first") : s) << "y"
  s
end
p g(true), g(false)

# The mutator never runs on the slot the return arm leaves: a bang
# method, a frozen literal, concat's answer, an Array, an instance variable
def up(c)
  s = +"a"
  (c ? s : (return "e")).upcase!
  s
end
p up(true), up(false)

def fz(c)
  s = "lit"
  (c ? s : (return "e")) << "x"
  s
rescue FrozenError => e
  e.class
end
p fz(true), fz(false)

def con(c)
  s = +"a"
  t = (c ? s : (return "e")).concat("b", "c")
  [s, t.equal?(s)]
end
p con(true), con(false)

def arr(c)
  a = [1]
  (c ? a : (return :e)) << 2
  a
end
p arr(true), arr(false)

def iv(c)
  @s = +"a"
  (c ? @s : (return "e")) << "x"
  @s
end
p iv(true), iv(false)

# In a block, where the return leaves the method
def blk(list)
  s = +""
  list.each { |e| (e ? s : (return "early:#{s}")) << "x" }
  s
end
p blk([1, 1]), blk([1, nil, 1])

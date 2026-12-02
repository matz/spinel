# `obj.attr = []` (or `{}`, Array.new, Hash.new) through an attr writer or a
# Struct member answers the container it stored, built at the slot's kind
# where the attribute holds elements elsewhere: a method ending in the write
# answers it, and a local that takes it is the same object as the attribute.

class Ctx
  attr_accessor :items, :names, :map, :adjacent
end

def reset(ctx)
  ctx.items = []
end

def reset_names(ctx)
  ctx.names = Array.new
end

def reset_map(ctx)
  ctx.map = {}
end

def run(ctx)
  adj = ctx.adjacent = {}
  adj.size
end

c = Ctx.new
c.items = [1]
c.names = ["a"]
c.map = {1 => 2.5}
c.adjacent = {"a" => 0}
p reset(c)
r = reset(c)
r << 5
p r, c.items
n = reset_names(c)
n << "b"
p n, c.names
m = reset_map(c)
m[3] = 1.5
p m, c.map
p run(c)
p((c.items = []).size)
x = (c.names = [])
x << "q"
p x, c.names.equal?(x)

S = Struct.new(:list, :table)

def clear_list(s)
  s.list = []
end

def clear_table(s)
  return s.table = {}
end

s = S.new([1], {"k" => 1})
p clear_list(s)
p clear_table(s)
t = (s.table = Hash.new)
t["z"] = 9
p t, s.table

# `c.vars ||= v` where c is `given || Ctx.new` and only nil is ever given:
# the parameter is boxed once the types have settled, and c with it.
class Ctx
  attr_accessor :vars, :n
  def initialize = @n = 1
end

def fresh = Ctx.new

def run(x, given)
  c = given || fresh
  return nil if c.nil?
  c.vars ||= {}
  c.vars[:a] = x
  c.vars ||= {b: 2}
  c.n += 1
  c.n &&= c.n + 1
  c
end

r = run(3, nil)
p r.vars[:a], r.vars.size, r.n

def pick(given)
  c = given.nil? ? Ctx.new : given
  c.vars ||= [1]
  c.vars
end
p pick(nil)

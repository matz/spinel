# method(:name) on main, of a module's method Object has from a top-level
# include: one that may not run (the capture raises NameError where it has
# not), and one of a module that has the method from a module it includes.
module McA
  def mc_f(x = 1) = "A#mc_f#{x}"
end
module McB
  include McA
end
include McB if ARGV.empty?
m = method(:mc_f)
p m.call, m.call(3), m.owner, m.name, m.arity
p [1, 2].map(&method(:mc_f))

module McC
  def mc_g = :c
end
include McC if ARGV.size > 5
begin
  method(:mc_g)
rescue NameError => e
  p e.class, e.name
end

module McD
  def mc_h = :d
end
module McE
  include McD
end
include McE
p method(:mc_h).call, mc_h

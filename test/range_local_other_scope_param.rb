# A Range local whose only assignment is a Range literal reads as that
# literal even when another method has a parameter of the same name: that
# parameter binds a local of its own method. The walk below keeps its
# chunked polls (sp_walk_lit) and the take its literal prefix (sp_take_lit);
# the Makefile's infer-test checks both shapes.

def other_ro(ro) = ro.first
def other_rt(rt) = rt.first

def walk_lit
  ro = (1...4)
  s = 0
  ro.each { |k| s += k }
  s
end

def take_lit
  rt = (5..)
  rt.take(3)
end

p other_ro(7..8)
p other_rt(9..10)
p walk_lit
p take_lit

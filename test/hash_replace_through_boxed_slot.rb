# A replace, a merge! or an index write through an ivar, a global or a
# class variable that holds a Hash written there from a local takes that
# Hash's own literal along, boxed or not: `@g = g; @g.replace(...)` with
# `g = @g` read back, and a slot that is boxed for its other writes.
g = { a: 1 }
@g = g; @g.replace({ 3 => 2 }); g = @g
p g
k = { a: 1 }
@k = k; @k[3] = 2; k = @k
p k
m = { a: 1 }
@m = m; @m.merge!({ 3 => 2 }); m = @m
p m

j = { a: 1 }
@j = ARGV.empty? ? j : 1
@j.replace({ 3 => 2 })
p j
u = { a: 1 }
@u = ARGV.empty? ? u : 1
@u.merge!({ "u" => 2.5 })
p u

h = { a: 1 }
$h = h
$h.replace({ "s" => 2.5 })
p h, $h
b = { a: 1 }
$b = ARGV.empty? ? b : 1
$b.replace({ "s" => 2 })
p b

class C
  @@h = { a: 1 }
  def self.r = @@h.replace({ 3 => 2.5 })
  def self.h = @@h
end
C.r
p C.h

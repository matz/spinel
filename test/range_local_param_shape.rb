# A Range local whose only assignment is a Range literal walks as that
# literal reads (exclusive, closed), but a parameter or a block-local of the
# same name binds the local too, to a value the literal does not describe:
# before the assignment each walk below reads the caller's Range. (Each case
# has a name of its own: a second write of a name anywhere already keeps
# the literal from being read.)

def id(x) = x

# a required parameter walked before its exclusive literal
def req(ra)
  s = 0
  ra.each { |k| s += k }
  ra = (1...3)
  [s, ra.size]
end

# assigned only on one path
def cond(rb, n)
  rb = (id(0)...n) if n > 0
  t = []
  rb.each { |k| t << k }
  t
end

# ...with literal ends
def litc(rg, n)
  rg = (0...4) if n > 0
  t = []
  rg.each { |k| t << k }
  t
end

# an optional parameter whose default is inclusive
def opt(n, rc = (1..3))
  rc = (0...n) if n > 5
  t = []
  rc.each { |k| t << k }
  t
end

# a lambda's parameter
lam = ->(rd) do
  s = 0
  rd.each { |k| s += k }
  rd = (1...3)
  s
end

# an endless Range taken, then a closed literal
def endless(re)
  t = []
  re.each { |k| t << k; break if k > 3 }
  re = (1..3)
  t
end

# a block-local, nil until the block assigns it
def blocal
  t = []
  [1, 2].each do |i; rf|
    rf = (0...i)
    rf.each { |k| t << k }
  end
  t
end

# a define_method block reads its def's parameter (the block's scope closes
# over the def's locals): walked, taken, and sized before the literal
class DmEach
  def self.mk(rm) = define_method(:dm_each) { s = 0; rm.each { |k| s += k }; rm = (1...3); s }
end
class DmTake
  def self.mk(rn) = define_method(:dm_take) { x = rn.take(2); rn = (5..); x }
end
class DmSize
  def self.mk(rp) = define_method(:dm_size) { x = rp.size; rp = (1..); x }
end
DmEach.mk(1..3)
DmTake.mk(1..3)
DmSize.mk(1..3)

p req(1..3)
p cond(1..3, 0)
p cond(1..3, 2)
p litc(1..3, 0)
p litc(1..3, 2)
p opt(1)
p opt(7)
p lam.call(1..4)
p endless(1..)
p blocal
p DmEach.new.dm_each
p DmTake.new.dm_take
p DmSize.new.dm_size

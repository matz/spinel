# An alias of an initialize a class with a written superclass defines under
# a condition the run decides takes that def where the branch ran, and the
# superclass's initialize where it did not: the nearest one up the chain,
# or BasicObject's (nil, no argument) where no class there defines one.
def try
  p yield
rescue ArgumentError => e
  puts e.message
end

class P
  def initialize(v = 9) = @p = v
end
class S < P
  if ENV["SPINEL_NO_SUCH_VAR"].nil? then def initialize(v = 0) = @s = v end
  alias reset initialize
  public :reset
  def get = [@s, @p]
end
s = S.new(1)
p s.get
p s.reset(2)
p s.get

class T < P
  if ENV["SPINEL_NO_SUCH_VAR"] then def initialize(v = 0) = @s = v end
  alias reset initialize
  public :reset
  def get = [@s, @p]
end
t = T.new(1)
p t.get
p t.reset(2)
p t.get
p t.reset
p t.get

class G0
  def initialize(a, b = 2, &blk) = (@g = [a, b, blk&.call])
end
class G1 < G0
end
class G2 < G1
  if ENV["SPINEL_NO_SUCH_VAR"] then def initialize(v = 0) = @s = v end
  alias reset initialize
  public :reset
  def get = [@s, @g]
end
g = G2.new(1)
p g.get
try { g.reset(7, 8) { 9 } }
p g.get
try { g.reset }

class H0
end
class H1 < H0
  if ENV["SPINEL_NO_SUCH_VAR"] then def initialize(v = 0) = @s = v end
  alias reset initialize
  public :reset
end
h = H1.new
try { h.reset }
try { h.reset(1) }

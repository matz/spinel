# spinel: not-cruby -- CRuby runs the initialize the class had before
# An alias of an initialize a class defines under a condition the run
# decides, where the branch did not run and the initialize the class had
# before is one this does not follow (a module's, a superclass's that
# calls super, a builtin superclass's), raises NotImplementedError where
# the alias is called; where the branch ran it takes the def.
def try
  p yield
rescue NotImplementedError => e
  puts e.class
end

module M
  def initialize(v = 7) = @m = v
end
class S
  include M
  if ENV["SPINEL_NO_SUCH_VAR"] then def initialize(v = 0) = @s = v end
  alias reset initialize
  public :reset
  def get = [@s, @m]
end
s = S.new(1)
p s.get
try { s.reset(2) }

class U
  include M
  if ENV["SPINEL_NO_SUCH_VAR"].nil? then def initialize(v = 0) = @s = v end
  alias reset initialize
  public :reset
  def get = [@s, @m]
end
u = U.new(3)
try { u.reset(4) }
p u.get

class D
  define_method(:initialize) { |v = 5| @d = v } if ENV["SPINEL_NO_SUCH_VAR"]
  if ENV["SPINEL_NO_SUCH_VAR"] then def initialize(v = 0) = @s = v end
  alias reset initialize
  public :reset
end
try { D.new.reset }

class K0
  def initialize(v) = (@k = v; super())
end
class K1 < K0
  if ENV["SPINEL_NO_SUCH_VAR"] then def initialize(v = 0) = @s = v end
  alias reset initialize
  public :reset
end
try { K1.new(1).reset(2) }

class Er < StandardError
  if ENV["SPINEL_NO_SUCH_VAR"] then def initialize(v = 0) = @s = v end
  alias reset initialize
  public :reset
end
er = Er.new("m")
try { er.reset("n") }
p er.message

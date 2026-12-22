# An alias of an initialize a class body defines under a condition the run
# decides takes that def where the branch ran, and BasicObject#initialize
# (nil, no argument) where it did not
class Ran
  if ENV["SPINEL_NO_SUCH_VAR"].nil? then def initialize(v = 0) = @s = v end
  alias reset initialize
  public :reset
  def get = @s
end
r = Ran.new(1)
p r.get
p r.reset(2)
p r.get
p r.reset
p r.get
p Ran.private_method_defined?(:initialize)

class Skipped
  if ENV["SPINEL_NO_SUCH_VAR"] then def initialize(v = 0) = @s = v end
  alias reset initialize
  public :reset
  def get = @s
end
s = Skipped.new
p s.get
p s.reset
p s.get
begin
  s.reset(3)
rescue ArgumentError => e
  puts e.message
end

class Hidden
  if ENV["SPINEL_NO_SUCH_VAR"].nil? then def initialize(v = 0) = @s = v end
  alias_method :again, :initialize
  def get = @s
  def redo(v) = again(v)
end
h = Hidden.new(5)
p h.redo(6), h.get
begin
  h.again(7)
rescue NoMethodError => e
  puts e.message
end

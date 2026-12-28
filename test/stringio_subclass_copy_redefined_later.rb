# A copy of a StringIO subclass's object runs the initialize_copy that stands when it is made: none yet, the first,
# or a later one, by a typed copy, one in a method that runs before and after, and a boxed one.
require "stringio"

class Plain
  def initialize_copy(o); super; @z = 5; end
  attr_reader :z
end

class Late < StringIO
  def k = @k
end
def typed = Late.new(+"a").dup
def boxed = [Late.new(+"b"), Plain.new].map(&:dup)
def cloned = [Late.new(+"c"), Plain.new].map(&:clone)
def show
  t, b, c = typed, boxed, cloned
  p [t.read, t.k], [b[0].read, b[0].k, b[1].z], [c[0].read, c[0].k, c[1].z]
end

show
p Late.new(+"d").dup.k
class Late
  def initialize_copy(o); super; @k = 2; end
end
show
p Late.new(+"d").dup.k
class Late
  def initialize_copy(o); super; @k = 3; end
end
show
p Late.new(+"d").dup.k

# the hook of a module, included once an object may exist
module Copied
  def initialize_copy(o); super; @k = 7; end
  def k = @k
end
class Mixed < StringIO
  include Copied
end
d = Mixed.new(+"m").dup
p d.read, d.k

# A mixin of a builtin module that lacks a name (extend Kernel, include
# Comparable) leaves the calls of that name at the version of their point.
class H
  def v = 1
end
f = -> { H.new.v }
p f.()
class H
  extend Kernel if ARGV.size > 99
  def v = 2
end
p f.()
class J
  def initialize = @x = 1
  attr_reader :x
end
g = -> { J.new.x }
p g.()
class J
  case ARGV.size
  when 99 then extend Kernel
  end
  def initialize = @x = 2
end
p g.()
class K
  def v = 1
end
h = -> { K.new.v }
p h.()
class K
  include Comparable
  def v = 2
end
p h.()
K.extend Kernel
p h.()

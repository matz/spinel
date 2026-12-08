# The default inspect shows the instance variables a class's private
# instance_variables_to_inspect names (Ruby 4.0), in the object's own order;
# nil shows them all, and anything but an Array or nil raises TypeError.
# Active Model's Error hides its @base this way.
class Error
  def initialize
    @base = Object.new
    @attribute = :name
  end

  private
    def instance_variables_to_inspect
      [:@attribute].freeze
    end
end

puts Error.new.inspect.sub(/0x\h+/, "0x1")

class A
  def initialize = (@a = 1; @b = 2; @c = 3)
  private def instance_variables_to_inspect = [:@c, :@a, :@zz, :@a]
end
class B
  def initialize = (@a = 1)
  private def instance_variables_to_inspect = nil
end
class C
  def initialize = (@a = 1; @b = 2)
  def instance_variables_to_inspect = []
end
class D < A
  def initialize = (super; @d = 4)
end
class E
  def initialize = (@a = 1; @b = 2)
  private def instance_variables_to_inspect = instance_variables - [:@a]
end
class F
  def initialize(x) = (@x = x; @y = :y)
  private def instance_variables_to_inspect = [:@y]
end
puts [A.new, B.new, C.new, D.new, E.new, F.new(F.new(1))].map { |o| o.inspect.gsub(/0x\h+/, "0x1") }
p [A.new, 1][0].inspect.sub(/0x\h+/, "0x1")
puts A.new.to_s.sub(/0x\h+/, "0x1")

class R
  def initialize(f)
    if f then @b = 1; @a = 2 else @a = 3; @b = 4 end
    @c = 5
  end
  private def instance_variables_to_inspect = [:@a, :@c]
end
class U
  def initialize(f) = (@x = 1 if f; @y = 2)
  def set_z = @z = 3
  private def instance_variables_to_inspect = [:@x, :@z]
end
module Quiet
  private def instance_variables_to_inspect = [:@shown]
end
class M
  include Quiet
  def initialize = (@shown = "s"; @hidden = [1, 2])
end
class N
  def initialize(list) = (@list = list; @k = 1)
  private def instance_variables_to_inspect = @list
end
[R.new(true), R.new(false), U.new(true), U.new(false), U.new(false).tap(&:set_z), M.new, N.new(nil), N.new([:@k]), N.new([:@list, "@k"])].each do |o|
  puts o.inspect.gsub(/0x\h+/, "0x1")
end
puts [M.new, 1].inspect.gsub(/0x\h+/, "0x1")
h = { m: M.new }
puts h.inspect.gsub(/0x\h+/, "0x1")
begin
  N.new("x").inspect
rescue TypeError => e
  puts e.message
end

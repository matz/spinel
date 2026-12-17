# A module's attr_reader, attr_writer and attr_accessor reach a class that
# includes the module under a condition or in a block, where the include ran.
module M
  attr_reader :x
end
class C
  include M if ARGV.empty?
end
c = C.new
c.instance_variable_set(:@x, 5)
p c.x

module N
  attr_accessor :y
  attr_writer :z
  def z_val = @z
end
class D
  1.times do include N end
  def initialize; @y = 5; end
end
d = D.new
p d.y
d.y = 9
p d.y
d.z = 3
p d.z_val
p D.include?(N), D.instance_method(:y).arity, D.instance_method(:y=).arity

class E
  include N if ARGV.size > 5
end
e = E.new
p e.respond_to?(:y)
p((e.y rescue $!.class))

class F
  include N
end
f = F.new
f.y = 4
p f.y

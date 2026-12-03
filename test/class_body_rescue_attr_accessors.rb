# An attr_* declaration in a class body with a rescue clause, or in a
# begin with rescue in a class body, defines its methods where it runs,
# as the defs beside it do.
class A
  attr_accessor :x
  attr_reader :r
  attr_writer :w
  def initialize = @r = 7
  def w_value = @w
  def y = 2
rescue => e
  p e
end
a = A.new
a.x = 3
a.w = 9
p a.x, a.r, a.w_value, a.y
p a.respond_to?(:x=), a.respond_to?(:w)

class B
  begin
    attr_accessor :z
    Integer("bad")
  rescue ArgumentError
    puts "B rescued"
  end
end
b = B.new
b.z = "zed"
p b.z, b.respond_to?(:z=)

class C
  attr_writer :late
  raise "late"
rescue => e
  p e.message
end
c = C.new
c.late = 5
p c.instance_variable_get(:@late)

# A block instance_eval and its kin run on a value that may be an object or a class reads and writes that value's own instance variables.
class A1; def initialize = @x = 1; end
class C1; @x = 9; end
[A1.new, C1].each { |o| p o.instance_eval { @x } }
class A2; def initialize = @x = 1; end
class C2; @x = 9; end
module M2; @x = "m"; end
[A2.new, C2, M2].each { |o| p o.instance_exec(1) { |k| [k, @x] } }
[A2.new, C2].each { |o| o.instance_eval { @x = 5 } }
[A2.new, C2].each { |o| p o.instance_eval { @x += 1; @x } }
[A2.new, C2].each { |o| p o.instance_eval { instance_variable_get(:@x) } }
[A2.new, C2].each { |o| p o.instance_eval { self.class } }
class K3; @iv = 3; end
class N3; @iv = 4; def self.iv = @iv; end
xs = [K3, N3]
xs.each { |c| c.instance_eval { @iv += 1 } }
p xs.map { |c| c.instance_variable_get(:@iv) }, N3.iv
xs.each { |c| c.class_eval { @iv = c.name } }
p xs.map { |c| c.instance_variable_get(:@iv) }, N3.iv
xs.each { |c| c.class_eval { @nu ||= [c.name]; @nu << 1 } }
p xs.map { |c| c.instance_eval { @nu } }
xs.each { |c| c.class_exec(5) { |v| x = (@z = v); p x, @z } }
p N3.instance_variables.sort
class A4
  def initialize = @x = 1
  attr_reader :x
  def twice = @x * 2
  private def hid = @x * 3
end
class C4
  @x = 9
  class << self
    attr_reader :x
    def twice = @x * 2
    private def hid = @x * 3
  end
end
list = [A4.new, C4]
list.each { |o| p o.instance_eval { [@x, twice, hid] } }
list.each { |o| o.instance_eval { @x += 1 } }
p list.map(&:x)
list.each { |o| o.instance_exec(10) { |k| @x = @x + k; @y = k } }
p list.map(&:x), list.map { |o| o.instance_variable_get(:@y) }
list.each { |o| p o.instance_eval { [1, 2].map { |k| @x + k } } }
def peek(o) = o.instance_eval { @x }
p peek(A4.new), peek(C4), peek(3), peek(nil)
puts list.first.inspect.sub(/0x\h+/, "")
class P5
  def initialize(t) = @t = t
  def own_ie(*a, &b) = [:proxy, @t]
end
class A5; def initialize = @x = 1; end
class B5; def initialize = @x = 2; end
[A5.new, B5.new, P5.new(5)].each { |o| p((P5 === o ? o.own_ie { @x } : o.instance_eval { @x })) }
a = A5.new
p((P5 === a ? a.own_ie { @x } : a.instance_eval { @x }))
b = P5.new(3)
p((P5 === b ? b.own_ie { @x } : b.instance_eval { @x }))
def run(o, &b) = o.instance_eval(&b)
p run(A5.new) { @x }
class C5; @x = 9; end
[A5.new, C5].each { |o| p((P5 === o ? o.own_ie { @x } : o.instance_eval { @x })) }
class A6
  def initialize = @x = 1
end
class C6; @x = 9; end
class K6; @iv = 3; end
class N6; @iv = 4; end
xs = [K6, N6]
xs.each { |c| c.class_eval { @z = 5 } }
list = [A6.new, C6]
list.each { |o| o.instance_eval { @x = 1; @y = 1 } }
puts list.first.inspect.sub(/0x\h+/, "")
p list.first.instance_variables

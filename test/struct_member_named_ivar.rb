# An instance variable named as a Struct's member is the instance's own,
# beside the member: a literal instance_variable_set writes it, typed or
# boxed, and leaves the member alone
Mark = Struct.new(:line, :col)
class Ed
  attr_reader :line
  def initialize = @x = 1
end

def put(o, v)
  o.instance_variable_set(:@line, v)
end

ed = Ed.new
p put(ed, 3), ed.line
m = Mark.new(1, 2)
p put([m, ed][0], 4)
p m, m.line, m == Mark.new(1, 2)
p m.instance_variable_get(:@line), m.instance_variable_defined?(:@line), m.instance_variables
x = [m, 1][0]
p x.instance_variable_get(:@line), x.instance_variable_defined?(:@line), x.instance_variables
p m.dup.instance_variable_get(:@line)
m.line = 8
p m.instance_variable_get(:@line), m.line

# typed
Pt = Struct.new(:a, :b)
t = Pt.new(1, 2)
p t.instance_variable_defined?(:@a), t.instance_variable_get(:@a)
p t.instance_variable_set(:@a, "own")
p t, t.a + 1, t.instance_variable_get(:@a), t.instance_variable_defined?(:@a), t.instance_variable_defined?(:@b)
p t.instance_variables, Pt.new(3, 4).instance_variables
begin
  t.freeze.instance_variable_set(:@a, 1)
rescue FrozenError => e
  puts e.message
end

# a Struct nothing writes such a name on
Cold = Struct.new(:q)
p Cold.new(1).instance_variable_defined?(:@q), Cold.new(1).instance_variable_get(:@q)

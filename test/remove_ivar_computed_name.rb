# remove_instance_variable with a name held in a local, a String or a
# Symbol, removes the ivar it names on an instance of a class of the
# program and answers its value, as the literal form does.
class P
  def initialize(f) = @f = f
  def set(v) = @y = v
  def label(s) = @s = s
end
c = P.new(1.5)
c.set(4)
c.label("lbl")
p c.remove_instance_variable(:@f)
name = "@y"
p c.remove_instance_variable(name)
sym = :@s
p c.remove_instance_variable(sym)
p c.instance_variable_defined?(:@y)
begin
  c.remove_instance_variable(name)
rescue NameError => e
  p e.message
end
bad = "zz"
begin
  c.remove_instance_variable(bad)
rescue NameError => e
  p e.message
end

class Q < P
  def extra(v) = @z = v
end
q = Q.new(2.5)
q.extra(:zz)
n = ARGV.empty? ? "@z" : "@f"
p q.remove_instance_variable(n)

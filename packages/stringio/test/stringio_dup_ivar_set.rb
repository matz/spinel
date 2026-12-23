require "stringio"
# a variable set by a name the run gives is on the copy before its hook runs
class N < StringIO
  def initialize_copy(o)
    super
    $stdout.puts instance_variable_get(("@" + "tag").to_sym).inspect
  end
end
x = N.new(+"a")
x.instance_variable_set(("@" + "tag").to_sym, 5)
p x.dup.instance_variable_get(("@" + "tag").to_sym)
p x.clone.instance_variable_get(("@" + "tag").to_sym)
# a subclass's object copied where its class is typed as the one above it, with and without a hook there
class P < StringIO
  def me = dup
  def cl = clone
  def get = instance_variable_get(("@" + "u").to_sym)
end
class C < P
  def tag = instance_variable_set(("@" + "u").to_sym, 6)
end
class Q < StringIO
  def initialize_copy(o); super; $stdout.puts "hook"; end
  def me = dup
  def cl = clone
  def get = instance_variable_get(("@" + "u").to_sym)
end
class R < Q
  def tag = instance_variable_set(("@" + "u").to_sym, 7)
end
c = C.new(+"c"); c.tag
p c.me.class, c.me.get, c.cl.get
r = R.new(+"r"); r.tag
y = r.me
z = r.cl
p y.class, y.get, z.get

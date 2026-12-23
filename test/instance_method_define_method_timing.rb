# A deferred lookup can run on both sides of define_method, even if
# the program never constructs an instance of either class.
class Provider
end
class Child < Provider
end

def read(k)
  m = k.instance_method("late_render_xyz")
  p m.name, m.owner, m.arity
rescue NameError => e
  p e.name, e.receiver
end

k = ARGV.empty? ? Child : Provider
read(k)
read(Provider)
class Provider
  define_method("late_render_xyz") { |x| x }
end
read(k)
read(Provider)

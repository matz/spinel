# The same query site can run on both sides of a class reopening.
class Base
end
class Child < Base
end

def ask(klass, name, inherit)
  p klass.public_method_defined?(name, inherit)
  p klass.private_method_defined?(name, inherit)
end

def query
  ask(Base, "later", false)
  ask(Child, :later, true)
  ask(Child, :later, false)
  ask(Child, :secret, false)
end

query
class Base
  def later = 1
end
class Child
  private def secret = 2
end
query

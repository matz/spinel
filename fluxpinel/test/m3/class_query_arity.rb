module Mix
end
class Base
end

def check
  p yield
rescue ArgumentError, NoMethodError => e
  p e.class, e.message
end

check { Mix.superclass }
check { Mix.superclass(1) }
check { Mix.singleton_class.superclass }
check { Base.superclass }
check { Base.superclass(1) }
check { Base.subclasses(1) }
check { Base.allocate(1).class }
check { Base.name(1) }
check { Mix.name(1) }
check { Mix.singleton_class.name(1) }

def Mix.superclass(x) = x
def Base.name(x) = x
def Base.allocate(x) = x
p Mix.superclass(:own), Base.name(:name), Base.allocate(:allocated)

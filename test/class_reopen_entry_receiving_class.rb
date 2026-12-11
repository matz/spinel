# A Module method defined behind a run-time condition, in a program that
# reopens Class, called on a class value from a method that may run before
# the definition: the call takes the version entry of the reopening's class
# method, which runs on whichever class the call is on. The entry took no
# receiving class while the calls on a class value passed one: the C did
# not compile. A large application program's Module#redefine_method, which
# Active Support defines under `unless :to_s.to_s.frozen?`, is this shape.
class Class
  def class_attr_x = 1
end
class Target; end
class Other; end
def early(k) = k.redefine_it(:z) { 0 }
p(begin; early(Target); rescue NoMethodError => e; e.class; end)
unless ENV["SPINEL_NOPE_X"]
  class Module
    def redefine_it(method, &block) = (block ? "#{name}.#{method} with block" : "#{name}.#{method} bare")
  end
end
p Target.redefine_it(:a) { 1 }
p Other.redefine_it(:b)
k = [Target, Other][ARGV.size]
p early(k)
p early(Other)

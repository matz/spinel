# A class method another one asks for a name, and that takes a method of the
# class on the way: the lookup may raise, so the name is not decided without it.
class Base
  def self.target
    unused = instance_method(:missing)
    :foo
  end

  def self.wrap(name)
    orig = instance_method(target)
    define_method(name) { orig.bind_call(self) + 1 }
  end
end

class Job < Base
  def foo = 1
  wrap :bar
end

p Job.new.bar

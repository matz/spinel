# A method added to Object that sends a held name of a Kernel function, with forwarded arguments,
# to an object whose class does not define it, in a program where other classes define it
module Tryable
  def try_bang(*args, &b) = __send__(*args, &b)
end
class Object; include Tryable; end

class Tool
  def select = yield(5)
  def format = "tool"
  def rand = 4
end

name = ->(s) { ARGV.empty? ? s : :x }

class Bare
end

b = Bare.new
p b.try_bang(name[:rand]).class
p b.try_bang(name[:rand], 1).class
p b.try_bang(name[:rand], 1.0).class
p b.try_bang(name[:format], "%d", 6)
p b.try_bang(name[:format], "%s-%s", 6, 7)
p b.try_bang(name[:select], [[1], [], []]).class rescue p $!.class
p b.try_bang(name[:select], [[1], [], []], nil).class rescue p $!.class

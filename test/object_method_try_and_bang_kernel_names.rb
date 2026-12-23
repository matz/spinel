# try (public_send) and try_bang (__send__) in one program, sending Kernel names to classes with and without their own
module Tryable
  def try(*args, &b) = public_send(*args, &b)
  def try_bang(*args, &b) = __send__(*args, &b)
end
class Object; include Tryable; end
class Tool
  def select = yield(5)
  def format = "tool"
  def rand = 4
end
class Another
  def rand = 5
  def format = :own
  def select = :sel
end
class Bare; end
name = ->(s) { ARGV.empty? ? s : :x }
b = Bare.new
p b.try_bang(name[:rand]).class
p b.try_bang(name[:select], [[1], [], []]).class rescue p $!.class
p b.try_bang(name[:select], [[1], [], []], nil).class rescue p $!.class
p b.try(name[:format], "%s", 8) rescue p $!.class
p Another.new.try_bang(name[:rand]), Another.new.try_bang(name[:format]), Another.new.try_bang(name[:select])

# The parameters of a method written in C follow its arity
def show(m) = p([m.name, m.arity, m.parameters])
[BasicObject, Object, Module, Class, String, Exception, StandardError, Thread::Mutex, Thread::SizedQueue, Random, Struct, Integer].each do |c|
  p c
  show c.instance_method(:initialize)
end
[Class.new, Class.new(StandardError), Class.new(Module)].each { |c| show c.instance_method(:initialize) }
class Named; def initialize(a, b = 1, *c, d:, &e) = nil; end
show Named.instance_method(:initialize)
class None; def initialize = super; end
show None.allocate.method(:initialize).super_method
show "a".method(:length)
show "a".method(:replace)
show [].method(:push)
show [].method(:concat)
show({}.method(:store))
show 1.method(:+)
show Comparable.instance_method(:clamp)
show Comparable.instance_method(:between?)
show Process.method(:setpgid)
show Dir.method(:chroot)
class String; alias size_too size; end
show "a".method(:size_too)
# an initialize of a builtin class or of its superclass, also through unbind
def sizes(m) = p([m.arity, m.parameters])
[ClosedQueueError, Process::Tms, StopIteration, KeyError, SystemExit, Errno::ENOENT, Range, Regexp, Proc, Symbol, Float, Queue].each { |c| sizes c.instance_method(:initialize) }
class Closing < ClosedQueueError; end
class Dice < Random; end
sizes Closing.instance_method(:initialize)
sizes Dice.instance_method(:initialize)
[Random.new(1), Object.new, 1, "a", Thread::Mutex.new, SizedQueue.new(1), StandardError.new].each do |o|
  sizes o.method(:initialize)
  sizes o.method(:initialize).unbind
end

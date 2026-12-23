# A block or a Proc of the script as the block of an instance_eval or an
# instance_exec of the kernel (test/kernel/app.rb): the block runs with the
# object of the kernel as self. Only make test-host runs this file, and
# CRuby requires the kernel for its answer.

c = FxKernel.make("c")
c.bump(3)
d = FxKernel.make("d")
d.bump(5)
# a block of the script: self is the Counter, and a call with no receiver
# is a call of the Counter
p c.on_self { n + 1 }, c.on_self { name }, c.on_self { equal?(c) }
p c.on_self_with(4) { |k| n * k }
# a Proc of the script as the block, on two objects
pr = proc { n }
p c.on_self(&pr), d.on_self(&pr)
# a plain call of the same Proc keeps the self of the script
whose = proc { self.class }
p whose.call, c.on_self(&whose), whose.call
# a block that the kernel keeps, and runs after the call that passed it
k = FxKernel::Keeper.make
k.keep { self.class }
p k.fire_on_self, k.fire(1)
# the block reads and writes the locals of the script
seen = []
c.on_self { seen << n }
d.on_self { seen << n }
p seen
# a block in the block has the same self
p c.on_self { [1, 2].map { |i| i + n } }
# a raise in the block passes the kernel
begin
  c.on_self { raise IOError, "in the block" }
rescue IOError => e
  puts "#{e.class}: #{e.message}"
end
# a name that the Counter does not have
begin
  c.on_self { no_such_name }
rescue NameError => e
  puts e.is_a?(NameError)
end
# a def in the block defines a singleton method of the object
c.on_self { def twice = n * 2 }
p c.twice, d.respond_to?(:twice), c.singleton_methods
# with the class as self, a def defines a class method
p FxKernel::Counter.on_class { name }
FxKernel::Counter.on_class { def kind = "counter" }
p FxKernel::Counter.kind, c.respond_to?(:kind)

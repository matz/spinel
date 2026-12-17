# A block literal handed to a method of a name some method takes `&block` by
# is rebindable only when such a method may keep the block: one that only
# runs it, or hands it to an iterator that runs it, leaves it on its maker.
class Wrap
  def initialize(items) = (@items = items)
  def each(&block)
    @items.each(&block)
    self
  end
end

class Keeper
  def initialize = (@hooks = [])
  def on(&block) = (@hooks << block)
  def relay(&block) = on(&block)
  def run(o) = @hooks.each { |h| o.instance_exec(&h) }
end

class Tally
  def initialize = (@sum = 0)
  def add(xs)
    Wrap.new(xs).each { |x| @sum += x }
    [1, 2].each { |x| @sum += x * 10 }
    @sum
  end
end

class Rec
  def initialize = (@n = 1)
end

p Tally.new.add([1, 2, 3])
k = Keeper.new
k.on { @seen = :yes }
k.relay { @relayed = true }
r = Rec.new
k.run(r)
p r.instance_variables

# `Box.new(&b)` reaches Box#initialize, which keeps it, though a `new` of
# another class only runs its block.
class Other
  def self.new(&b) = b.call
end

class Box
  def initialize(&b) = (@b = b)
  def run(o) = o.instance_exec(&@b)
end

class Maker
  def register(&b) = Box.new(&b)
  def go = register { @boxed = 5 }
end

# A forwarding chain longer than any fixed number of rounds still keeps.
def f0(k, &b) = f1(k, &b)
def f1(k, &b) = f2(k, &b)
def f2(k, &b) = f3(k, &b)
def f3(k, &b) = f4(k, &b)
def f4(k, &b) = f5(k, &b)
def f5(k, &b) = f6(k, &b)
def f6(k, &b) = f7(k, &b)
def f7(k, &b) = f8(k, &b)
def f8(k, &b) = f9(k, &b)
def f9(k, &b) = f10(k, &b)
def f10(k, &b) = f11(k, &b)
def f11(k, &b) = f12(k, &b)
def f12(k, &b) = f13(k, &b)
def f13(k, &b) = f14(k, &b)
def f14(k, &b) = f15(k, &b)
def f15(k, &b) = f16(k, &b)
def f16(k, &b) = f17(k, &b)
def f17(k, &b) = k.on(&b)

class Chain
  def go(k) = f0(k) { @chained = true }
end

# `Proc.new(&b)` keeps the block whatever another class's initialize does.
class Runner
  def initialize(&b) = (@v = b.call)
end

class ProcMaker
  def keep(&b) = Proc.new(&b)
  def go = keep { @made = 7 }
end

# A bare `super` hands the block on without naming it.
class BaseFactory
  def self.new(&b) = b
end

class Factory < BaseFactory
  def self.new(&b) = super
end

class FactoryUser
  def register(&b) = Factory.new(&b)
  def go = register { @factored = 5 }
end

# `proc(&b)` on self is Kernel#proc, not another class's `proc`.
class Runs
  def proc(&b) = b.call
end

class KernelProcMaker
  def keep(&b) = proc(&b)
  def go = keep { @kproc = 8 }
end

# ... and so is `Kernel.proc(&b)`, which no `proc` of the program's answers.
class ExplicitKernelProcMaker
  def keep(&b) = Kernel.proc(&b)
  def go = keep { @kproc2 = 9 }
end

# A method reached through an alias keeps the block as the one it names.
class AliasRuns
  def keep(&b) = b.call
end

class AliasHolder
  def store(&b) = (@saved = b)
  alias keep store
  def saved = @saved
end

class AliasMaker
  def relay(h, &b) = h.keep(&b)
  def go(h) = relay(h) { @aliased = 10 }
end

Other.new { 1 }
r2 = Rec.new
Maker.new.go.run(r2)
k2 = Keeper.new
Chain.new.go(k2)
k2.run(r2)
Runner.new { 1 }
r2.instance_exec(&ProcMaker.new.go)
r2.instance_exec(&FactoryUser.new.go)
Runs.new.proc { 1 }
r2.instance_exec(&KernelProcMaker.new.go)
r2.instance_exec(&ExplicitKernelProcMaker.new.go)
AliasRuns.new.keep { 1 }
ah = AliasHolder.new
AliasMaker.new.go(ah)
r2.instance_exec(&ah.saved)
p r2.instance_variables

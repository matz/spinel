class Sink
  def method_missing(name, &block) = yield

  def respond_to_missing?(name, all = false) = true
end

class Picks
  def initialize(arity)
    @arity = arity
    @value = :picks
  end

  def method_missing(name, &block) = run(&block)

  def respond_to_missing?(name, all = false) = true

  def run(&block)
    @arity ||= block.arity
    if @arity <= 0
      instance_eval(&block)
    else
      yield(self)
    end
  end
end

class Target
  def initialize = @value = :target
end

class Maker
  def initialize = @value = :maker

  def make(s) = proc { s.first_unlisted { @value } }
end

m = Maker.new
p Target.new.instance_exec(&m.make(Sink.new))
p Target.new.instance_exec(&m.make(Picks.new(1)))
p Target.new.instance_exec(&m.make(Picks.new(nil)))
p m.make(Picks.new(1)).call

# In a block that runs on a named class or module, the builder's own receiver stays too.
class Keeper
  def initialize = @value = :keeper

  def method_missing(name, &block)
    @block = block
    instance_eval(&@block)
  end

  def respond_to_missing?(name, all = false) = true
end

class Named
  @value = :named
end

module NamedModule
  @value = :named_module
end

k = Keeper.new
b = Picks.new(nil)
p Named.class_exec { k.first_unlisted { @value } }
p Named.class_eval { b.first_unlisted { @value } }
p Named.instance_eval { [1].map { k.first_unlisted { @value } } }
p NamedModule.module_exec { k.first_unlisted { @value } }
p NamedModule.instance_eval { k.first_unlisted { @value } }
Named.class_exec { k.first_unlisted { @value = :written } }
p Named.instance_variable_get(:@value), k.instance_variable_get(:@value)

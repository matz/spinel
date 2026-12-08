# A block handed on to `klass.new(&block)` for a class held in a variable keeps
# the local it increments, as the block of a constant's `new` does.
class Validator
  def initialize(options = {}, &block)
    @block = block
  end

  def run
    @block.call
  end
end

def make(klass, &block)
  klass.new(&block)
end

hits = 0
make(Validator) { hits += 1 }.run
p hits

class Topic
  def self.validators
    @validators ||= []
  end

  def self.validates_each(&block)
    validates_with(Validator, {}, &block)
  end

  def self.validates_with(*args, &block)
    options = args.pop
    args.each do |klass|
      validators << klass.new(options.dup, &block)
    end
  end
end

count = 0
Topic.validates_each { count += 1 }
Topic.validators.each(&:run)
Topic.validators.each(&:run)
p count

# initialize that runs the block at once, and one that ignores it
class Eager
  def initialize(&block)
    block.call
  end
end

class Ignoring
  def initialize(&block)
  end
end

ran = 0
make(Eager) { ran += 1 }
make(Ignoring) { ran += 10 }
p ran

# a class taken from an Array of classes
skipped = 0
[Eager, Ignoring].each { |k| make(k) { skipped += 1 } }
p skipped

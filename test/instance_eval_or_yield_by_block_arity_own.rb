# A builder that runs a block of arity 0 with instance_eval and yields itself
# to the others: a block with |**nil|, and a class with its own instance_eval.
class Lines
  attr_reader :rows

  def initialize(&blk)
    @rows = []
    if blk.arity <= 0
      instance_eval(&blk)
    else
      yield self
    end
  end

  def add(s) = @rows << s
end
p Lines.new { |**nil| add("a") }.rows
p Lines.new { |x, **nil| x.add("b") }.rows

def add(s) = puts("main #{s}")

# (its yield runs the block with the caller's self)
class Yielding
  attr_reader :rows

  def initialize(&blk)
    @rows = []
    if blk.arity <= 0
      instance_eval(&blk)
    else
      yield self
    end
  end

  def instance_eval(&blk) = yield
  def add(s) = @rows << s
end
p Yielding.new { add("a"); puts self }.rows
p Yielding.new { |x| x.add("b") }.rows

class Base
  def instance_eval(&blk) = yield
end

class Inheriting < Base
  def initialize(&blk)
    if blk.arity <= 0
      instance_eval(&blk)
    else
      yield self
    end
  end

  def add(s) = puts("inheriting #{s}")
end
Inheriting.new { add("c") }
Inheriting.new { |x| x.add("d") }

# (its instance_exec runs the block on the builder)
class Executing
  def initialize(&blk)
    if blk.arity <= 0
      instance_eval(&blk)
    else
      yield self
    end
  end

  def instance_eval(&blk) = instance_exec(&blk)
  def add(s) = puts("executing #{s}")
end
Executing.new { add("e") }
Executing.new { |x| x.add("f") }

# (no arity to ask)
class Direct
  def initialize(&blk) = instance_eval(&blk)
  def instance_eval(&blk) = yield
  def add(s) = puts("direct #{s}")
end
Direct.new { add("g") }

# (an instance_eval that the class gets or loses between two calls: CRuby's
# result or NotImplementedError)
def right?(want)
  yield == want
rescue NotImplementedError
  true
end

class Later
  attr_reader :rows

  def initialize(&blk)
    @rows = []
    if blk.arity <= 0
      instance_eval(&blk)
    else
      yield self
    end
  end

  def add(s) = @rows << s
end
p right?(["h"]) { Later.new { add("h") }.rows }
class Later
  def instance_eval(&blk) = yield
end

class Losing
  attr_reader :rows

  def initialize(&blk)
    @rows = []
    if blk.arity <= 0
      instance_eval(&blk)
    else
      yield self
    end
  end

  def instance_eval(&blk) = nil
  def add(s) = @rows << s
end
class Losing
  remove_method :instance_eval
end
p right?(["i"]) { Losing.new { add("i") }.rows }

# an override which `super`s into a parent's method rebinds as the parent does
class Rebinds
  def instance_eval(&b) = instance_exec(&b)
end
class Between < Rebinds; end
class SuperRows < Between
  attr_reader :rows
  def initialize(&blk)
    @rows = []
    instance_eval(&blk)
  end
  def instance_eval(&blk) = super(&blk)
  def keep(s) = @rows << s
end
def keep(s) = puts("main #{s}")
p SuperRows.new { keep("rebound") }.rows

# ...and one whose parent yields keeps the block's own self
class Yields
  def instance_eval(&b) = yield
end
class SuperYields < Yields
  attr_reader :rows
  def initialize(&blk)
    @rows = []
    if blk.arity <= 0
      instance_eval(&blk)
    else
      yield self
    end
  end
  def instance_eval(&blk) = super
  def keep(s) = @rows << s
end
p SuperYields.new { keep("lexical") }.rows

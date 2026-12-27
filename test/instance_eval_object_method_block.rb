# A method of Object's hands its named block to instance_eval, or calls it:
# the block runs on that receiver and shares the locals of the method around
# it, called from an object of a program class as from the top level. A
# top-level def that reads self is such a method too.
class Merger
  def initialize(context) = @context = context
  def tag = :merger
  def to_i = 10
end
class Object
  def with_merger(&block)
    m = Merger.new(self)
    block.arity.zero? ? m.instance_eval(&block) : block.call(m)
  end
  def on_merger(&block) = Merger.new(self).instance_eval(&block)
  def if_merger(&block)
    if block then Merger.new(self).instance_eval(&block) else :none end
  end
end
def top_merger(&block)
  to_s
  Merger.new(self).instance_eval(&block)
end
class Page
  def tag = :page
  def go
    local = 1
    with_merger { p tag, local, @context.class }
    with_merger { local += 1 }
    p local
    with_merger { |m| local += m.to_i }
    p local
    on_merger { local += 1; p tag }
    self.on_merger { local += 1 }
    p local
    if_merger { p [tag, local] }
    p if_merger
    top_merger { local += 1; p [tag, local] }
    local
  end
end
p Page.new.go
n = 1
top_merger { n += 1; p [tag, n] }

# a class with a method of the name of its own, or a module's, runs that one,
# and so does a class below it
class Own
  def tag = :own
  def on_merger(&block) = instance_eval(&block)
  def run = on_merger { p tag }
end
class Below < Own; end
Own.new.run
Below.new.run
module Loud
  def if_merger(&block) = instance_eval(&block)
end
class Mixed
  include Loud
  def tag = :mixed
  def run = if_merger { p tag }
end
Mixed.new.run

# the block handed on by a method of the caller's, one in another, and one
# that stays on the receiver the call names, where a name it reads is the
# caller's method alone
class Object
  def on_self(&block) = instance_eval(&block)
  def with_ten(&block) = block.call(10)
end
class Other; end
OTHER = Other.new
class Hand
  def helper = 5
  def pass(&block) = top_merger(&block)
  def passed
    i = 0
    pass { i += 1 }
    i
  end
  def nested
    i = 1
    top_merger { i += 100; with_ten { |x| i += x } }
    i
  end
  def named
    i = 0
    OTHER.on_self { i += 1; i = i + helper rescue i = -1 }
    i
  end
end
p Hand.new.passed, Hand.new.nested, Hand.new.named

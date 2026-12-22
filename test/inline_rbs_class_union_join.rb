# A declared union of classes under one base of the program's own leaves
# the slot to inference, which joins it at the base as it does with no
# declaration; a union of unrelated classes, or one with a builtin or a
# module in it, stays boxed.

class Base
  def n = 1
  def label = "base"
end
class Forest < Base
  def n = 10
end
class Learner < Base
  def label = "learner"
end

# the field and the initializer's parameter declared
class Holder
  # @rbs @model: Forest | Learner

  attr_reader :model
  #: (Forest | Learner model) -> void
  def initialize(model) = @model = model
end

# the field declared only
class Keeper
  # @rbs @model: Forest | Learner

  attr_reader :model
  def initialize(model) = @model = model
end

# a method's parameter and return declared
#: (Forest | Learner m) -> Integer
def score(m) = m.n + 1

#: (Integer i) -> (Forest | Learner)
def pick(i) = i.even? ? Forest.new : Learner.new

# @rbs type est = Forest | Learner
class Aliased
  # @rbs @model: est

  def initialize(model) = @model = model
  def model = @model
end

hs = [Holder.new(Forest.new), Holder.new(Learner.new)]
p hs.sum { |h| h.model.n }
p hs.map { |h| h.model.label }
p hs.map { |h| h.model.class }
ks = [Keeper.new(Forest.new), Keeper.new(Learner.new)]
p ks.sum { |k| k.model.n }
p score(Forest.new) + score(Learner.new)
p (0..3).map { |i| pick(i).label }
p [Aliased.new(Forest.new), Aliased.new(Learner.new)].map { |a| a.model.n }

# unrelated classes, a builtin beside a class
class Left; def n = 2; end
class Right; def n = 3; end
class Pair
  # @rbs @x: Left | Right

  def initialize(x) = @x = x
  def x = @x
end
p [Pair.new(Left.new), Pair.new(Right.new)].sum { |q| q.x.n }
class Mixed
  # @rbs @x: Forest | String

  def initialize(x) = @x = x
  def x = @x
end
p [Mixed.new(Forest.new), Mixed.new("s")].map { |q| q.x.class }

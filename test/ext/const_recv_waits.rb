# Untyped --ext-entry methods share a registry held in a constant: fit
# stores a Holder of a Forest or a Learner, and kind answers which one it
# holds. The class facts walked kind's call on R before R's value had
# reached the constant, and took the rule of a builtin receiver: the answer
# held any builtin and what the arguments hold (the host's any value), and
# kept it once R's Registry arrived. Holder's @model boxed. (fit making a
# Base of its own, Single, is what brings that walk order about here.)
# ext-test checks @model is a Base pointer and runs const_recv_waits_host.c.
module ExtCRW
  class Base
    def initialize(n) = @n = n
  end
  class Forest < Base
    def kind = [@n, 1].size - 1
  end
  class Learner < Base
    def kind = [@n, 2].size
  end
  class Single < Base
    def size = @n
  end
  class Holder
    def initialize(model) = @model = model
    attr_reader :model
  end
  class Registry
    def initialize = @a = nil
    def add(k, x) = @a = x
    def get(k) = @a
  end
  R = Registry.new
  def self.fit(k)
    R.add(k, k.odd? ? Holder.new(Forest.new(k)) : Holder.new(Learner.new(k)))
    Single.new(k).size
  end
  def self.kind(k) = R.get(k).model.kind
end

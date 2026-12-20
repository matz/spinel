# An Integer parameter of methods the host calls. The --ext-entry methods
# share a registry held in a constant: fit stores a Holder of a Forest or
# a Learner, and sum answers which one it holds. The host hands the
# parameter a Integer and nothing else (its C type is int64_t), but the class
# facts seeded it as any value. Stored in a field, that value reached every
# read through the registry, and Holder's @model boxed. ext-test checks
# @model is a Base pointer and runs scalar_param_host.c with 3 and 4.
module ExtSPI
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
  #: (Integer k) -> Integer
  def self.fit(k)
    R.add(k, k.odd? ? Holder.new(Forest.new(k)) : Holder.new(Learner.new(k)))
    Single.new(k).size ? 1 : 0
  end
  #: (Integer k) -> Integer
  def self.sum(k) = R.get(k).model.kind
end

# `include M` and `prepend M` in a `class << self` body run M's included and
# prepended hooks, with the singleton class for `base`.
module Tracked
  SEEN = []
  def self.included(base)
    SEEN << base.inspect
    base.const_set(:LIMIT, 3)
    base.class_eval do
      const_set(:STEP, 2)
      def added = "added"
    end
    base.attr_accessor :slot
    note(base)
  end
  def self.note(base) = puts("note #{base}")
  def own = "own"
end

class Meter
  class << self
    include Tracked
    p LIMIT
    def limit = LIMIT
    def step = STEP
  end
end
p Meter.limit, Meter.step, Meter.added, Meter.own
Meter.slot = 4
p Meter.slot

# in a module, with self for the receiver
module Conf
  class << self
    self.include Tracked
    def limit = LIMIT * 10
  end
end
p Conf.limit, Conf.added

# in a class body, as before
class Plain
  include Tracked
  def limit = LIMIT
end
p Plain.new.limit, Plain.new.added
p Tracked::SEEN

# prepend, and a hook with a return of its own, which is called
module Front
  def self.prepended(base)
    base.const_set(:SIDE, "front")
  end
end
module Early
  def self.included(base)
    return if base.nil?
    puts "early #{base}"
  end
end
class Door
  class << self
    prepend Front
    include Early
    def side = SIDE
  end
end
p Door.side
class << Door
  include Early
end

# several modules: the last one's hook first
module First
  def self.included(base) = puts("first #{base}")
end
module Second
  def self.included(base) = puts("second #{base}")
  def self.extended(base) = puts("not run")
end
class Pair
  class << self
    include First, Second
  end
end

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

# reflection on `base` asks the singleton class, as it does written in the body
module Guarded
  def self.included(base)
    p base.instance_methods(false).sort, base.method_defined?(:own_flag)
    base.class_eval do
      def own_flag = :guarded unless method_defined?(:own_flag)
    end
  end
end
class Gate
  class << self
    def own_flag = :own
    include Guarded
  end
end
p Gate.own_flag

# `base` in a block that runs with another self is still the singleton class
module Origin
  def self.included(base)
    base.define_method(:origin) { base.inspect }
  end
end
class Source
  class << self
    include Origin
  end
end
module Outer
  class Inner
    class << self
      include Origin
    end
  end
end
class Derived < Source; end
p Source.origin, Outer::Inner.origin, Derived.origin

# the class written as a constant path
class Outer::Compact
  class << self
    include Origin
  end
end
class Outer::Opened; end
class << Outer::Opened
  include Origin
end
p Outer::Compact.origin, Outer::Opened.origin

# the path is read from the top, so a constant the body writes does not change it
module Elsewhere; class Compact; end; end
class Outer::Compact
  Outer = Elsewhere
  class << self
    include Origin
  end
end
p Outer::Compact.origin

# a class a builder makes
Record = Struct.new(:a) do
  class << self
    include Origin
  end
end
p Record.origin

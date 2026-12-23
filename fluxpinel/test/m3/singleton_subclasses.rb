class Base; end
class Child < Base; end
module Mod; end

obj = Base.new
def obj.extra = 1

p Base.subclasses
p Base.singleton_class.subclasses
p Mod.singleton_class.subclasses
p obj.singleton_class.subclasses
p [Mod.respond_to?(:subclasses), Mod.singleton_class.respond_to?(:subclasses)]

# super inside a module extended onto a module's singleton class (ActiveSupport::DescendantsTracker pattern)
module Tracker
  def subclasses
    super.reject { |_| false }
  end
end

module ModWithTracker
  class << self
    extend Tracker
  end
end

p ModWithTracker.singleton_class.subclasses

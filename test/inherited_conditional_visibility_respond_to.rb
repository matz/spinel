# respond_to? on an inherited method, or a module's, follows a visibility word
# written under a condition once the run makes it, and not before. Each shape
# has its own classes, so no line leans on another's.
on = ARGV.size == 0

class OpenBase
  private def a = 1
end
class OpenKid < OpenBase
  public :a if ARGV.size == 0
end
p OpenKid.new.respond_to?(:a), OpenKid.new.respond_to?(:a, true)

class ShutBase
  def a = 1
end
class ShutKid < ShutBase
  private :a if ARGV.size == 0
end
p ShutKid.new.respond_to?(:a), ShutKid.new.respond_to?(:a, true)

class SkipBase
  private def a = 1
  def b = 2
end
class SkipKid < SkipBase
  public :a if ARGV.size == 1
  private :b if ARGV.size == 1
end
p SkipKid.new.respond_to?(:a), SkipKid.new.respond_to?(:b)

module OpenMod
  private def a = 1
end
class OpenIncluder
  include OpenMod
  public :a if ARGV.size == 0
end
p OpenIncluder.new.respond_to?(:a)

module ShutMod
  def a = 1
end
class ShutIncluder
  include ShutMod
  private :a if ARGV.size == 0
end
p ShutIncluder.new.respond_to?(:a)

# the answer changes where the word runs
class LaterBase
  private def a = 1
end
class LaterKid < LaterBase
end
p LaterKid.new.respond_to?(:a)
class LaterKid
  public :a if ARGV.size == 0
end
p LaterKid.new.respond_to?(:a)

# a boxed receiver, and self
class BoxBase
  private def a = 1
end
class BoxKid < BoxBase
  public :a if ARGV.size == 0
  def mine = respond_to?(:a)
end
[BoxKid.new, 1].each { |o| p o.respond_to?(:a) }
p BoxKid.new.mine

# a subclass, and a slot that may hold either class
class SlotBase
  private def a = 1
end
class SlotKid < SlotBase
  public :a if ARGV.size == 0
end
class SlotGrand < SlotKid
end
p SlotGrand.new.respond_to?(:a)
p [SlotBase.new, SlotKid.new, SlotGrand.new][on ? 1 : 0].respond_to?(:a)

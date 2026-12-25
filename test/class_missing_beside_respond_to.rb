# A class's own respond_to_missing? is asked beside another class that defines
# respond_to?, on the class written as a constant.
class Other
  def respond_to?(name, all = false) = name == :other
end

class Hook
  def self.one = 1
  def self.respond_to_missing?(name, all)
    puts "ask #{name} #{all}"
    name == :dyn || (all && name == :closed)
  end
end
class Below < Hook; end
class Plain; end

Hook.respond_to?(:unused)
p Hook.respond_to?(:dyn), Hook.respond_to?(:one), Hook.respond_to?(:closed), Hook.respond_to?(:closed, true)
p Below.respond_to?(:dyn), Below.respond_to?(:absent), Plain.respond_to?(:dyn)
name = :dyn
p Hook.respond_to?(name)

module Given
  def respond_to_missing?(name, all) = name == :given
end
class Taker
  extend Given
end
module Own
  def self.respond_to_missing?(name, all) = name == :own
end
p Taker.respond_to?(:given), Taker.respond_to?(:other), Own.respond_to?(:own)

# a class with a respond_to? of its own does not ask the hook
class Both
  def self.respond_to?(name, all = false) = name == :both
  def self.respond_to_missing?(name, all) = true
end
class BothBelow < Both; end
p Both.respond_to?(:both), Both.respond_to?(:dyn), BothBelow.respond_to?(:both), BothBelow.respond_to?(:dyn)
p Other.new.respond_to?(:other), Other.new.respond_to?(:dyn)

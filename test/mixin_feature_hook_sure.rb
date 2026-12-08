# A feature hook's body stands for the mixin only where that is sure;
# elsewhere the mixin is Module's own.

# A long run of returns under conditions: the mixin is left
$a = ARGV.empty?
$b = false
module Guards
  def self.append_features(base)
    if $a; return if $b; end
    if $a; return if $b; end
    if $a; return if $b; end
    if $a; return if $b; end
    if $a; return if $b; end
    if $a; return if $b; end
    if $a; return if $b; end
    if $a; return if $b; end
    if $a; return if $b; end
    if $a; return if $b; end
    if $a; return if $b; end
    if $a; return if $b; end
    if $a; return if $b; end
    if $a; return if $b; end
    if $a; return if $b; end
    if $a; return if $b; end
    if $a; return if $b; end
    if $a; return if $b; end
    if $a; return if $b; end
    if $a; return if $b; end
    super
  end
  def m = :m
end
class C1
  include Guards
end
p C1.new.m

# A return's operand is still computed
$ran = false
module Ret
  def self.append_features(base)
    return ($ran = true)
  end
  def self.included(base)
    $seen = $ran
  end
  def m = :m
end
class C2
  include Ret
end
p $ran, $seen, C2.include?(Ret), C2.new.respond_to?(:m)

# A hook a condition removes before the include
module Gone
  def self.append_features(base)
    $hook = true
  end
  def m = :m
end
if ARGV.empty?
  class << Gone
    remove_method :append_features
  end
end
class C4
  include Gone
end
p $hook, C4.include?(Gone), C4.new.respond_to?(:m)

# A module's own instance def of extend_object is not its hook for `extend self`
module Self
  def extend_object(base)
    $ext = base
  end
  def m = :m
  extend self
end
p $ext, Self.respond_to?(:m), Self.m
class C5; extend Self; end
p $ext, C5.respond_to?(:m)

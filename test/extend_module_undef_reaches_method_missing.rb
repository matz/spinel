# A method a module undefines is not the class's when the class extends the
# module: the class side's lookup stops at the undef and the class's
# method_missing answers, as in CRuby. A method the module defines again
# after its undef, and one it leaves alone, come over as before.
module Gone
  def hi = :gone
  undef hi
  def again = :first
  undef again
  def again = :again
  def kept = :kept
end
class L
  extend Gone
  def self.method_missing(n, *a) = [:hook, n]
end
p L.hi
p L.again
p L.kept

# A call made before the module's undef still runs the method; one after it
# reaches the hook.
module Later
  def lo = :old
end
class E
  extend Later
  def self.method_missing(n, *a) = [:ehook, n]
end
p E.lo
module Later
  undef lo
end
p E.lo

# An alias made before the undef keeps the method under its own name.
module Aliased
  def hi = :aliased
  alias hey hi
  undef hi
end
class F
  extend Aliased
  def self.method_missing(n, *a) = [:fhook, n]
end
p F.hey
p F.hi

# With no method_missing, the call raises NoMethodError.
class N
  extend Gone
end
begin
  N.hi
rescue NoMethodError => e
  puts "NoMethodError #{e.name}"
end

# The undef stops the lookup ahead of a superclass's class method of the name.
class Par
  def self.hi = :par
end
class Kid < Par
  extend Gone
  def self.method_missing(n, *) = [:kid, n]
end
p Kid.hi
class Kid2 < Par
  extend Gone
end
begin
  Kid2.hi
rescue NoMethodError => e
  puts "NoMethodError #{e.name}"
end

# A lazy block's call runs when the value is taken, after a later def.
module Lz
  def hi = :old
end
class LzC
  extend Lz
  def self.method_missing(n, *) = :lzhook
end
module Lz
  undef hi
end
lz = [1].lazy.map { LzC.hi }
module Lz
  def hi = :new
end
p lz.first

# A bare call in the class's body after the module's undef reaches the
# class's hook; with no hook, a variable-like call raises NameError.
module Bare
  def hi = :old
  undef hi
end
class BareC
  extend Bare
  def self.method_missing(n, *) = [:bare, n]
  p hi()
  p hi
end
class BareD
  extend Bare
  begin
    hi
  rescue NameError => e
    p e.class
  end
end

# A module both extended modules include stands once, after the later one's
# own: the method of the earlier extend answers ahead of its undef.
module SharedX
  def hi = :old
  undef hi
end
module SharedA
  include SharedX
  def hi = :shared_a
end
module SharedY; end
module SharedB
  include SharedY
  include SharedX
end
module SharedQ; end
class SharedC
  extend SharedA
  extend SharedB
  def self.method_missing(*) = :missing
end
p SharedC.hi
SharedC.extend SharedQ

# The same with no module shared: the undef stops the lookup though a later
# extend leaves the class side's chain to be read module by module.
module LoneM
  def hi = :old
end
module LoneQ; end
class LoneC
  extend LoneM
  def self.method_missing(*) = :lone_missing
end
module LoneM
  undef hi
end
p LoneC.hi
LoneC.extend LoneQ

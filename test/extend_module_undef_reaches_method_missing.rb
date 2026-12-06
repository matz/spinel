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

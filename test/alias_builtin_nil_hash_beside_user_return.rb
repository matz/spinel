# An alias of the builtin nil? or hash runs the builtin, also when a class of
# the program defines the name with another return type.
class Object
  def blank? = false
end

class Array
  alias_method :none_here?, :nil?
  alias code hash
end

class Hash
  alias_method :none_here?, :nil?
  alias_method :code, :hash
end

class Probe
  def nil? = :maybe

  def hash = "probe"
end

p Probe.new.nil?, Probe.new.hash, Probe.new.blank?
p [].blank?, [1].none_here?, {}.none_here?
a = [1, 2]
p a.code == a.hash, a.code.class
p({ a: 1 }.code == { a: 1 }.hash)

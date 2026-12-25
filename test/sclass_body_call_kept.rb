# Calls of a `class << self` body which keep their meaning: a block runs with
# its own self, and an attribute of the name may come from Object.
class Object
  attr_accessor :slot
end
class Rg
  def self.build(&b) = new.instance_eval(&b)
  def self.item(x) = [:c, x]
  def item(x) = [:i, x]
  def self.slot = :own
  class << self
    p Rg.build { item(1) }
    l = -> { item(5) }
    p Rg.instance_exec(&l)
    p respond_to?(:slot)
  end
end

class Mm
  def self.x = :own
  class << self
    def self.method_missing(n, *a) = [:mm, n]
    p(x == :x)
  end
end

# a class method of the name on Object is the singleton class's too
class Object
  def self.osx = :osx
end
class Ob
  def self.osx = :own
  class << self
    p respond_to?(:osx)
    begin
      osx
      p :ok
    rescue NameError
      p :nox
    end
  end
end

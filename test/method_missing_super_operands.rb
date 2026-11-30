# A super into BasicObject#method_missing passes the name as it was when the
# super began, whatever a later operand writes to its variable; the message
# names the class by Module's own to_s, so a class's `self.to_s` does not run.
class A
  def method_missing(name, *args)
    super(name, (name = :changed))
  end
end
begin; A.new.foo; rescue NoMethodError => e; p [e.class, e.name, e.message, e.args]; end

class B
  def method_missing(name, *args)
    super(name, (name = "str"))
  end
end
begin; B.new.foo; rescue => e; p [e.class, e.message]; end

class C
  def self.to_s; "Xc"; end
  def method_missing(name, *args) = super
end
begin; C.new.foo; rescue NoMethodError => e; p [e.class, e.message]; end

class Pr
  def self.method_missing(n, *a) = "Zp"
  def self.to_s; zork; end
  def method_missing(n, *a) = super
  def run = bar
end
begin; Pr.new.run; rescue NameError => e; p [e.class, e.message]; end
begin; Pr.new.baz; rescue NameError => e; p [e.class, e.message]; end

class Hs < Hash
  def self.to_s = "HZ"
  def method_missing(n, *a) = super
end
begin; Hs.new.foo; rescue NoMethodError => e; p [e.class, e.message]; end

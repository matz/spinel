# A class that undefines a top-level method's name stops the lookup there:
# its objects' Method of the name is a NameError and their send of it a
# NoMethodError, also for a subclass, while other objects still reach the
# top-level method.

def marker = [:top, self.class]

class Item; undef_method :marker; end
class Kid < Item; end
class Other; end
class Again < Item
  def marker = :again
end

def try_method(o)
  o.method(:marker).call
rescue NameError => e
  [e.class, o.class]
end

p Other.new.method(:marker).call
begin
  Item.new.method(:marker)
  p :bound
rescue NameError => e
  p e.class
end
begin
  p Kid.new.method(:marker).call
rescue NameError => e
  p e.class
end
p Again.new.method(:marker).call
begin
  p Item.new.send(:marker)
rescue NoMethodError => e
  p e.class
end
begin
  p Kid.new.__send__(:marker)
rescue NoMethodError => e
  p e.class
end
p Other.new.send(:marker)
[Item.new, Kid.new].each { |o| p try_method(o) }
p [try_method(Kid.new), Other.new.method(:marker).call]

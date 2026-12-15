# The NoMethodError of a super that finds no method has the name, the
# arguments and the receiver.

module P1
  def go(*a, **k) = super
end
class Q1; include P1; end
begin
  Q1.new.go(1, 2, k: 3)
rescue NoMethodError => e
  p e.name, e.args, e.receiver.class, e.message
end

# A class and a module as the receiver.
class Q2; extend P1; end
begin
  Q2.go
rescue NoMethodError => e
  p e.name, e.args, e.receiver, e.message
end
module Q3; extend P1; end
begin
  Q3.go(:x)
rescue NoMethodError => e
  p e.name, e.args, e.receiver, e.message
end

# The name is the first name of an alias.
class Q4
  def al = super
  alias_method :bl, :al
end
begin
  Q4.new.bl
rescue NoMethodError => e
  p e.name, e.message
end

# The main object.
def top_go = super
begin
  top_go
rescue NoMethodError => e
  p e.name, e.receiver.equal?(self), e.message
end

# A super after an undef.
module MetaP
  def new(*) = (super rescue [$!.class, $!.name, $!.args, $!.receiver, $!.message])
end
class MetaC; def self.new(*) = :own; end
class << MetaC; undef_method :new; end
MetaC.singleton_class.prepend(MetaP)
p MetaC.new(1)

# An earlier include in a module does not hide a superclass method
# until the class includes that module. A second path may run first.
# spinel: defer-refusals: 2:Child Parent :builtin Branch Parent Parent :first
# spinel: defer-message: instance_method of a builtin method
module Inner
  include Enumerable
end
class Parent
  def map = :parent
end
class Child < Parent
  def map = :child
  k = ARGV.empty? ? Child : Parent
  read = -> { k.instance_method(:map) }
  p read.call.owner
  remove_method :map
  p read.call.owner
  include Inner
  begin
    p read.call.owner
  rescue NotImplementedError
    p :builtin
  end
end

module Left
end
module Right
  include Inner
end
class Branch < Parent
  def map = :branch
end
k = ARGV.empty? ? Branch : Parent
lookup = -> { k.instance_method(:map) }
p lookup.call.owner
class Branch
  remove_method :map
end
p lookup.call.owner
module Left
  include Inner
end
p lookup.call.owner
class Branch
  include Left
end
begin
  p lookup.call.owner
rescue NotImplementedError
  p :first
end
class Branch
  include Right
end
lookup.call

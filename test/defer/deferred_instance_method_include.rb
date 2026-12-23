# A kept lookup can run on both sides of an include, even inside the
# first class body. Only reaching the builtin raises under deferral.
# spinel: defer-refusals: 2:Child Parent :builtin :child Late Parent
# spinel: defer-message: instance_method of a builtin method
class Parent
  def map = :parent
end
class Child < Parent
  def map = :child
  k = ARGV.empty? ? Child : Parent
  lookup = -> { k.instance_method(:map) }
  saved = lookup.call
  p saved.owner
  remove_method :map
  p lookup.call.owner
  include Enumerable
  begin
    p lookup.call.owner
  rescue NotImplementedError
    p :builtin
  end
  p saved.bind_call(Child.new)
end

class Late < Parent
  def map = :first
end
target = ARGV.empty? ? Late : Parent
read = -> { target.instance_method(:map) }
p read.call.owner
class Late
  remove_method :map
end
p read.call.owner
class Late
  include Enumerable
end
p read.call.owner

class Parent
  attr_accessor :value
end
class Child < Parent
  def value = :child
  def value=(n)
    @value = n + 10
  end
end

child = Child.new
reader = child.method(:value).super_method
writer = child.method(:value=).super_method
direct = Parent.instance_method(:value)
p reader.unbind == direct, reader.unbind.hash == direct.hash
p writer.unbind == Parent.instance_method(:value=), writer.unbind == direct
p writer.call(7), reader.call

# Losing the capture site must keep the same callable accessor body.
saved = [child.method(:value)].first
p saved.super_method.call

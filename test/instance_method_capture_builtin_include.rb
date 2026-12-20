# A user definition ahead of an included builtin shields the capture.
# Undef still stops lookup and a name the mixin lacks can reach Parent.
class Parent
  include Enumerable
  def map = :parent
  def label = :inherited
end
class Child < Parent
  def map = :child
  def label = :own
end

k = ARGV.empty? ? Child : Parent
capture = -> { k.instance_method(:map) }
label = -> { k.instance_method(:label) }
saved = capture.call
p saved.owner, label.call.owner
class Child
  remove_method :map, :label
end
p capture.call.owner, capture.call.bind_call(Child.new)
p saved.bind_call(Child.new), label.call.owner, label.call.bind_call(Child.new)
class Child
  undef_method :map
end
begin
  p capture.call.owner
rescue NameError => e
  p e.name
end

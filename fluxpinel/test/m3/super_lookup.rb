class Parent
  def value = [:parent]
end

module Layer
  def value = [:layer, *super]
end

class Child < Parent
  include Layer
  def value = [:child, *super]
  alias other value
end

child = Child.new
2.times { p child.value, child.other }
Child.prepend(Layer)
2.times { p child.value, child.other }
class Parent
  def value = [:changed]
end
2.times { p child.value, child.other }
class Parent
  undef value
end
2.times do
  child.value
rescue NoMethodError => e
  p e.name
end
class Parent
  def value = [:restored]
end
p child.value, child.other

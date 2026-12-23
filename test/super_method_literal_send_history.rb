# Neither spelling has become a direct call when the load history is recorded.
class Parent
  def read = :old
end
class Child < Parent
  def read = :child
end
m = Child.new.method(:read)
saved = m.public_send(:super_method)
p saved.call
p m.send(:super_method).call
class Parent
  def read = :new
end
p m.public_send(:super_method).call
p m.__send__(:super_method).call
p saved.call

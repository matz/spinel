# The receiver used to fill a default belongs to its call, even when
# an earlier argument captures or invokes the same inherited method.
class Parent
  def self.details(arg, who = self) = [self, who]
end
class Child < Parent
end

p Parent.details(Child.method(:details))
p Child.details(Parent.method(:details))
p Parent.details(Child.details(0))
p Child.details(Parent.details(1))
p Parent.method(:details).call(Child.method(:details))

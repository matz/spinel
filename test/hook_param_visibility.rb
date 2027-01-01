module Feature
  def self.included(base)
    def base.value = :feature
  end
end
class Parent
  include Feature
  private_class_method :value
end
p Parent.respond_to?(:value)
p Parent.private_methods(false).include?(:value)
p Parent.singleton_methods(false).include?(:value)
p Parent.send(:value)

class Other
  include Feature
end
p Other.respond_to?(:value)
p Other.private_methods(false).include?(:value)
p Other.singleton_methods(false).include?(:value)
p Other.value

class Parent
  public_class_method :value
end
p Parent.private_methods(false).include?(:value)
p Parent.singleton_methods(false).include?(:value)
p Parent.value

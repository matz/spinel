class Parent
  def self.name = :not_builtin
end
class Child < Parent
  class << self
    alias label name
  end
end
p Child.label

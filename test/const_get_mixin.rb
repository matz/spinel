module Mix; Item = 1; end
class Parent; class Item; end; end
class Child < Parent
  include Mix
end
p Child.const_get(:Item)

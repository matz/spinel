module Other; class Item; end; end
class Child; end
begin
  p Child.const_get(:Item)
rescue NameError => e
  p :nameerror
end
p Child.const_defined?(:Item)

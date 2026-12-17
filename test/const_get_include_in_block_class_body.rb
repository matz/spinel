# const_get on a class whose include ran in a class body inside a block
# that surely runs.
module V
  class PV; end
  X = 5
end
module W
  Y = 7
end
class Person; end
1.times do
  class Person
    include V
  end
end
p Person.const_get("PV"), Person.const_get(:X)
begin
  p Person.const_get(:Y)
rescue NameError => e
  p e.message
end
[1, 2].each do |i|
  class Q
    include V
  end
end
p Q.const_get(:PV)
x = 1.then do
  class R
    include V
  end
  3
end
p R.const_get("X"), x

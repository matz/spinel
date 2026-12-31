class Sparse
  attr_accessor :tail
end

seed = Sparse.new
100.times { |i| seed.instance_variable_set("@x#{i}", i) }
seed.tail = 1
obj = Sparse.new
obj.tail = ["last"]
GC.start
p obj.instance_variables, obj.tail
p obj.instance_variable_defined?(:@x99)
obj.instance_variable_set(:@x99, nil)
obj.instance_variable_set(:@x0, 0)
p obj.instance_variables, obj.instance_variable_defined?(:@x99)
copy = obj.dup
p copy.remove_instance_variable(:@tail)
copy.tail = :again
p copy.instance_variables, obj.instance_variables
obj.freeze
begin
  obj.instance_variable_set(:@x1, true)
rescue FrozenError => e
  p e.class
end

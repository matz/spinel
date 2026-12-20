# Object#initialize_copy and its kin, sent to an object of the program's
# read out of an Array, run Object's.
class Plain
  attr_accessor :v
  def initialize(v); @v = v; end
end
a = Plain.new(1)
a = [a].first
a.send(:initialize_copy, Plain.new(5))
p a.v
a.send(:initialize_dup, Plain.new(6))
p a.v
a.send(:initialize_clone, Plain.new(7))
p a.v
a.send(:initialize_copy, (puts "arg"; Plain.new(8)))
p a.v
r = a.send(:initialize_copy, Plain.new(9))
p r.equal?(a)
p a.send(:initialize_dup, Plain.new(10)).v

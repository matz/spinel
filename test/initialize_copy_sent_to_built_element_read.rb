# Object#initialize_copy sent to an object read out of an Array literal
# built at the call (`[Plain.new, nil][0]`) answers the receiver, as one
# read out of a local Array does; the receiver is built once.
class Plain
  attr_accessor :v
end
r = [Plain.new, nil][0].send(:initialize_copy, Plain.new)
p r.class
n = 0
q = (n += 1; [Plain.new, nil][0]).send(:initialize_copy, Plain.new)
p q.class
p n

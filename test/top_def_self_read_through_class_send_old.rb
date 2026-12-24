def a_inspect = inspect
class K; end
puts K.send(:a_inspect)
puts K.new.send(:a_inspect).sub(/0x\h+/, "X")
puts K.__send__(:a_inspect)
puts K.instance_eval { a_inspect }
m = :a_inspect
puts K.send(m)

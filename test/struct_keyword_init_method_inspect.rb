# Method#inspect and #owner of a keyword_init Struct's member: the class is
# written as Class#inspect writes it, with (keyword_init: true), for the
# receiver's class and the owner.
K = Struct.new(:x, keyword_init: true)
class KS < K; end
D = Struct.new(:y)
class DS < D; end

m = KS.new(x: 1).method(:x)
p m
p m.owner
p KS.instance_method(:x)
p KS.instance_method(:x).owner
p K.instance_method(:x)
p K.new(x: 1).method(:x)
p K.new(x: 1).method(:x).owner
p K.new(x: 1).method(:x=)
p DS.new(1).method(:y)
p DS.new(1).method(:y).owner

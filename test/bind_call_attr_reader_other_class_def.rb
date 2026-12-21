# bind_call of an attribute reader's UnboundMethod, named by a class
# constant, where another class of the program defines a method of the
# same name that nothing calls.
class BcaA
  attr_reader :d
  def initialize = (@d = 13)
end
p BcaA.instance_method(:d).bind_call(BcaA.new)
BcaS = Struct.new(:d)
p BcaS.instance_method(:d).bind_call(BcaS.new(14))
class BcaB < BcaA
  def initialize = (@d = 15)
end
p BcaB.instance_method(:d).bind_call(BcaB.new)
p BcaA.instance_method(:d).bind_call(BcaB.new)
begin
  BcaB.instance_method(:d).bind_call(BcaA.new)
rescue TypeError => e
  puts e.message
end
class BcaOther
  def d
  end
end

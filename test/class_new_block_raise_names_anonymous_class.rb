# A call no method answers in a Class.new or Struct.new block, run before
# the class is assigned to its constant, raises naming the anonymous class
# as it is then: CRuby's #<Class:0x...>, not the constant's name.
C = Class.new do
  missing_cn rescue (p [$!.message.gsub(/0x\h+/, "X"), $!.receiver.to_s.gsub(/0x\h+/, "X")])
  def go = 1
end
S = Struct.new(:a) do
  missing_sn rescue (p [$!.message.gsub(/0x\h+/, "X"), $!.receiver.to_s.gsub(/0x\h+/, "X")])
  def go = a
end
p C.new.go, S.new(2).go

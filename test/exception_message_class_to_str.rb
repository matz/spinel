# A class given as an exception's message is its own to_str, ahead of its to_s, as an object's is
class Msg
  def to_str = "from to_str"
  def to_s = "from to_s"
end
e = ArgumentError.new("x").exception(Msg.new)
p e.message
class C
  def self.to_str = "class str"
end
p ArgumentError.new("x").exception(C).message
p ArgumentError.new(C).message, RuntimeError.exception(C).message
class E < StandardError; end
p E.new(C).message
begin
  raise E, C
rescue => e
  p e.message
end
class N
  def self.to_str = nil
end
p E.new(N).message
class W
  def self.to_str = 3
end
begin
  p E.new(W).message
rescue TypeError => e
  puts e.message
end
class TwoNames
  def self.to_str = "class str"
  def self.to_s = "class s"
end
class OnlyS
  def self.to_s = "only s"
end
[TwoNames, OnlyS].each do |k|
  raise ArgumentError, k
rescue => e
  puts e.message, e.to_s, e.inspect
end

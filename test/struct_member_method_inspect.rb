# Method#inspect and #owner of a Struct or Data member reached through a subclass
Base = Struct.new(:a, :b) do
  def total = a + b
end
class Sub < Base
  def own = 1
end
class Deep < Sub; end
Pair = Data.define(:x, :y)
class PairSub < Pair; end

[Base.new(1, 2), Sub.new(1, 2), Deep.new(1, 2)].each do |s|
  puts s.method(:a).inspect
  puts s.method(:b=).inspect
  puts s.method(:total).inspect.sub(/ \S+:\d+>/, ">")
  p s.method(:a).owner, s.method(:b=).owner
  p s.method(:a).unbind.inspect
end
puts Sub.instance_method(:b).inspect
puts Deep.instance_method(:a=).inspect
p Deep.instance_method(:a).owner
pd = PairSub.new(x: 1, y: 2)
puts pd.method(:x).inspect
p pd.method(:y).owner
puts Pair.new(x: 1, y: 2).method(:x).inspect

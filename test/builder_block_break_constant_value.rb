# A break out of the block of a Data.define or Struct.new whose class is
# written to a constant: the constant takes the break's value, and the
# class is named only where the constant holds it.
module BbcMake
  def make = new(5)
end
BbcData = Data.define(:a) do
  break 7 if ARGV.size > 99
  extend BbcMake
end
p BbcData.make.a
p BbcData.name

BbcStruct = Struct.new(:a) do
  break 8 if ARGV.size > 99
end
p BbcStruct.new(5).a
p BbcStruct.name

BbcEarly = Struct.new(:b) do
  break :early if ARGV.empty?
  def twice = b * 2
end
p BbcEarly

module BbcHolder
  Inner = Data.define(:c) do
    break 9 if ARGV.size > 99
  end
end
p BbcHolder::Inner.new(5).c
p BbcHolder::Inner.name

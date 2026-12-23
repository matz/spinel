# A break out of the block of a Data.define or Struct.new whose class is
# written to a local: the local takes the break's value.
module BbbMake
  def make = new(5)
end
d = Data.define(:a) do
  break 7 if ARGV.size > 99
  extend BbbMake
end
p d.make.a

s = Struct.new(:a) do
  break 8 if ARGV.size > 99
end
p s.new(5).a

t = Struct.new(:b) do
  break :early if ARGV.empty?
  def twice = b * 2
end
p t

u = Data.define(:c) do
  break if ARGV.empty?
end
p u

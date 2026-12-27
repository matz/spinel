# A splat asks a File for to_a alone: a to_ary the program gives File is not called. A File::Stat, which has neither, stays whole.
class File
  def to_ary = [:custom]
end
def m(*a) = p(a.size)
p [*File.open(__FILE__)].size
m(*File.open(__FILE__))
f = File.open(__FILE__)
x = *f
p x.size, x[1]
p [*File.stat(__FILE__)].size

# A `>` that a `<=>` answer's class gains later is not there before its def
# runs: until then the answer raises the builtin's error, as rb_cmpint does.
class R
  include Comparable
  def initialize(r) = @r = r
  def <=>(o) = @r
end
class StrCmp
  def <=>(o) = "x"
end
def eq(v)
  p R.new(v) == R.new(v)
rescue => e
  puts "#{e.class}: #{e.message}"
end
def all = ["x", :s, true, false].each { |v| eq(v) }
def sorted
  p [StrCmp.new, StrCmp.new].sort.size
rescue => e
  puts "#{e.class}: #{e.message}"
end
all
sorted
class FalseClass
  def >(o) = true
end
all
class String
  def >(o) = true
end
all
module Kernel
  def >(o) = true
end
all
module Comparable
  def >(o) = true
end
all

# An operator the program defines on Array takes its operand as written: only
# the builtin's converts one with #to_ary.
class Seven; def to_ary = [7]; end
class Bad; def to_ary = "bad"; end
class Array
  def +(o) = [:plus, o.class]
  def &(o) = [:and, o.class]
  def <=>(o) = [:cmp, o.class]
end
p([1] + Seven.new, [1] + Bad.new)
p([1] & Seven.new, [1] & Bad.new)
p([1] <=> Seven.new)
p([1, 7] - Seven.new, [1] | Seven.new)
begin
  [1] - Bad.new
rescue TypeError => e
  puts e.message
end
class Sub < Array; def -(o) = [:sub, o.class]; end
p(Sub.new - Seven.new)

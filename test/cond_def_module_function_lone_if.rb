# A def under a run-time if after a bare module_function is the module's
# too; where no arm ran, the NoMethodError names the receiver it ran on.
module K
  module_function
  if ARGV.empty?
    def twice(x) = x * 2
  end
end
p K.twice(4)
module L
  module_function
  if ARGV.size > 99
    def half(x) = x / 2
  elsif ARGV.size > 98
    def half(x) = x / 3
  end
end
begin
  p L.half(4)
rescue NoMethodError => e
  p e.message
end
class C
  include L
  def t = half(3)
end
begin
  p C.new.t
rescue NoMethodError => e
  p e.message
end
class D
  include K
  def t = twice(5)
end
p D.new.t

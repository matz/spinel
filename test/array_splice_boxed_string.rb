class String
  def to_ary(value) = [value]
end

x = ARGV.empty? ? "abc" : 42
a = [0, :end]
begin
  a[0, 1] = x
  p :ok
rescue ArgumentError => error
  p error.message, a.length
end
class String
  def to_ary = [1, 2]
end
class S < String; end

x = ARGV.empty? ? S.new("x") : 42
a = [0, :end]
a[0, 1] = x
p a

class S
  def to_ary = [3, 4]
end

a[0, 1] = x
p a

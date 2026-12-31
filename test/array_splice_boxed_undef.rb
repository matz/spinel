class String
  def to_ary = [1, 2]
end

class S < String
  undef_method :to_ary
end

x = ARGV.empty? ? S.new("x") : 42
a = [0, :end]
a[0, 1] = x
p a.length, a[0].equal?(x)
class T < String
end
y = ARGV.empty? ? T.new("y") : 42
a[0, 1] = y
p a

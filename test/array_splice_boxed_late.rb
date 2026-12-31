class Late; end
x = ARGV.empty? ? Late.new : 42
a = [0, :end]
a[0, 1] = x
p a[0].equal?(x)

class Late
  def to_ary(value) = [value]
end

begin
  a[0, 1] = x
  p :ok
rescue ArgumentError => error
  p error.message, a.length
end

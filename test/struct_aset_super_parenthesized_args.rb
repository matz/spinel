# A Struct subclass's []= that hands its key and value to super inside
# parentheses stores the value's type into the member, as plain super does.
$log = []
class Y < Struct.new(:n, :m)
  def []=(k, v)
    super(($log << k; k), ($log << v; v))
  end
end
y = Y.new(1, 2)
y[:n] = :sym
y[1] = "str"
p y
p $log

# The result of a String's own method is the method's, whatever the block's last value is
class String
  def instance_eval = yield(nil)
  def instance_exec(a = 2) = yield(a)
end
p("s".instance_eval { |x| x })
p("s".instance_exec(1) { |x| x })
y = "s".instance_exec { |x| x }
p y, y + 1
p("s".instance_exec(4) { |x| x * 2 } + 1)
p(("s".instance_eval { |x| x ? 1 : nil }).nil?)

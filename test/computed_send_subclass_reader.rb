# A subclass's own reader answers a computed send on self, though its superclass gets one of the name later.
class Base
  def go(n) = send(n, "%d", 7)
  def ask(n) = send(n)
end
class Sub < Base
  attr_reader :format
  def initialize = @format = "sub's"
end
class Plain < Base
end
p Sub.new.ask([:format, :x][0])
p Plain.new.go([:format, :x][0])
class Base
  attr_reader :format
end
p Sub.new.ask([:format, :x][0])

require_relative "objmethod"
class Target
  def add(n) = n + 1
end

m = CaptureMethod.capture(Target.new, :add)
p m.call(2), m.name, m.arity
sort = CaptureMethod.capture([3, 1], :sort)
p sort.call, sort.name, sort.arity
begin
  CaptureMethod.capture(5, :none)
rescue NameError => e
  p e.class
end
target = Target.new
named = CaptureMethod.capture(target, "add")
p named.receiver.equal?(target), named.call(9)

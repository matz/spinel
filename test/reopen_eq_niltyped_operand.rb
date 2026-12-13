# A reopened Time#== or Range#== answers when the operand is a call typed
# nil too: the receiver runs first, the call runs once, then the method.
$log = []
class Time
  def ==(o) = true
end
class Range
  def ==(o) = true
end
def nothing
  $log << :arg
  nil
end
def recv(x)
  $log << :recv
  x
end
t = [Time.at(0), 0][0]
r = [(1..2), 0][0]
p t == nothing, r == nothing
p t != nothing, r != nothing
p t == nil, r == nil
$log.clear
p recv(t) == nothing
p $log
$log.clear
p recv(r) != nothing
p $log

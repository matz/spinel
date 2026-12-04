# insert through a send by a run-time name, given an Integer as its block:
# CRuby raises TypeError at the call and stores nothing
def ins_send(o, m, *a, &b) = o.__send__(m, *a, &b)
y = [1]
n = 5
begin
  ins_send(y, :insert, 0, 8, &n)
  p :stored
rescue StandardError
  p :raised
end
p y

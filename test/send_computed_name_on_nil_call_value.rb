# A send by a name the run time gives (method with a computed name) on a
# call whose value is nil: the call runs once and the arms read nil
class Box
end
$n = 0
def y = yield
p y { $n += 1; nil }.method([:inspect, "emi"][0]).owner
p y { nil }.method([:to_s, 1][0]).call
p $n
begin
end

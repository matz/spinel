# A reopened Object#to_s that gives no String runs once for each bare
# Object.new that Array#join converts, and join uses Object's default text.
$calls = 0
class Object
  def to_s
    $calls += 1
    $calls == 1 ? nil : "SECOND"
  end
end
s = [Object.new].join(",")
p s.sub(/0x\h+/, "ADDR")
p $calls
$calls = 0
t = [1, Object.new, "x"].join("-")
p t.sub(/0x\h+/, "ADDR")
p $calls

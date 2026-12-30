# A reflected name can start with the byte of a scope or argument-count
# mark. It is still a Ruby name, even when the rest is decimal.
def ordinary = 42

begin
  method(:"\x041")
rescue NameError
  p :missing
end

begin
  Object.instance_method(:"\x011")
rescue NameError
  p :absent
end

p method(:ordinary).call

class Probe
  define_method(:"\x011") { 11 }
  define_method(:"\x041") { 41 }
end
p Probe.new.method(:"\x011").call
p Probe.new.method(:"\x041").call

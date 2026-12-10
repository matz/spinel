# A class method whose body is one `case` on its first parameter, each arm
# forwarding the parameters to one class method, is a dispatch the compiler
# decides at a call whose argument has a static class (cplan_case_forward):
# the call binds the arm's method. Every answer is the one the case gives.
module Pick
  def self.of(v = nil)
    case v
    when Integer then Pick.int(v)
    when Float then Pick.float(v)
    when String, Symbol then Pick.text(v)
    when nil then Pick.none(v)
    else raise ArgumentError, "no arm for #{v.inspect}"
    end
  end
  def self.int(v) = v * 2
  def self.float(v) = v / 2
  def self.text(v) = "<#{v}>"
  def self.none(_v = nil) = :none

  # an arm that is not one forwarding call: every call runs the case
  def self.wide(v)
    case v
    when Integer then v + 1
    else v
    end
  end
end

p Pick.of(21)
p Pick.of(3.0)
p Pick.of("s")
p Pick.of(:y)
p Pick.of(nil)
p Pick.of
# (Numeric is an ancestor of Integer: still the first arm that matches)
p Pick.of(2**10)
p Pick.wide(1)
p Pick.wide("x")

# an argument whose class is known only at run time takes the case
[1, 2.5, "z", nil].each { |v| p Pick.of(v) }
begin
  Pick.of([1])
rescue ArgumentError => e
  puts e.message
end

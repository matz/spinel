# Runtime visibility edits opening private methods and closing public yielding
# methods resolve freshly through call_plan when the opened branch ignores
# visibility.
class Gate
  def self.open_name(n) = public(n)
  def self.hide_name(n) = private(n)
  def secret(x) = x + 10
  def each_open(x) = yield(x + 20)
  private :secret
end

g = Gate.new
names = [:secret, :each_open]
p((g.secret(1) rescue $!.class))
Gate.open_name(names[0])
p g.secret(1)
p g.each_open(2) { |v| v * 2 }
Gate.hide_name(names[1])
p((g.each_open(2) { |v| v * 2 } rescue $!.class))

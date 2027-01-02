# A `send` whose name is a run-time value has an arm for every method the name
# may be. Where such an arm reaches an --rbs-seeded method through its version
# entry (a method a later reopening defines), the argument it hands is checked
# when the arm runs: it refused the build at synthetic line 0.

class Canvas
  def initialize(w) = @w = w
  def enc_a(r) = "a#{r.size}"
  def encode(name) = send(name, [1, "x"])
end

%w[enc_a].each { |n| puts Canvas.new(1).encode(n) }

class Canvas
  #: (Integer) -> bool
  def check_width!(n)
    raise ArgumentError, "bad" if n != @w
    true
  end

  def replace(v)
    check_width!(v.length)
    v
  end
end

c = Canvas.new(2)
p c.replace([1, 2])
begin
  c.replace([1])
rescue ArgumentError => e
  puts e.message
end

# The arm itself, where the name says so: the Array is no width either way
# (CRuby's body raises its own ArgumentError, the seeded one a TypeError).
begin
  c.encode("check_width!")
rescue ArgumentError, TypeError
  puts "refused"
end

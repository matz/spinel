# warn(uplevel: n) in a method that has a copy per argument type (a call
# with an Integer and a call with a Float): the copy records the frame of
# the method it was copied from, and the warning has the caller's line.
$stderr = $stdout
class Cal
  class << self
    def ok?(jd, start = 0)
      checked(start)
      true
    end

    private

    def checked(start)
      raise TypeError, "start is a String" if start.is_a?(String)
      sg = Float(start)
      return sg if sg > 10

      warn("invalid start is ignored", uplevel: 2)
      0.0
    end
  end
end
p Cal.ok?(1, 5)
p Cal.ok?(1, 2.5)
p Cal.ok?(1, 50)

# uplevel: 1 in the copied method
def scaled(v)
  warn("scaled is deprecated", uplevel: 1)
  return v * 2 if v.is_a?(Integer)
  v * 2.0
end
p scaled(3)
p scaled(1.5)

# an instance method, called from a method and from a block
class Box
  def put(v)
    warn("put is deprecated", uplevel: 1) if v.is_a?(Float)
    v
  end

  def fill
    put(1)
    put(0.5)
  end
end
b = Box.new
p b.put(2)
p b.put(2.5)
p b.fill
[1, 2].each { |i| b.put(i + 0.5) }

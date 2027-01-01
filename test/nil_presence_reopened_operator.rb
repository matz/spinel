# Assignment still establishes presence when a reopened operator returns nil.

class String
  def +(other)
    other.empty? ? nil : other
  end
end

class Example
  def set(flag, suffix)
    @value = flag ? ("a" + suffix) : "fallback"
  end
  def present = defined?(@value)
end

e = Example.new
p e.present
e.set(true, "")
p e.present
e.set(true, "x")
p e.present

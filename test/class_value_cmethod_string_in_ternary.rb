# A class method called on a Class value held in an accessor, as one arm of a
# conditional whose other arm is a dynamic call's String: the class method's
# String is its handle, and the conditional read it as bytes.
module Ad
  def self.q(n)
    "\"#{n}\""
  end
end

module AR
  class << self
    attr_accessor :adapter
  end
end
AR.adapter = Ad

class A
  def qq(name) = "a:#{name}"
end

class B
  def qq(name) = "b:#{name}"
end

def pick(o, name)
  quoted = name.include?(".") ? o.qq(name) : AR.adapter.q(name)
  "#{quoted}!"
end

[A.new, B.new].each do |o|
  puts pick(o, "x.y")
  puts pick(o, "z")
end

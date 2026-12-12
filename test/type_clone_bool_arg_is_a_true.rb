# Not decided false: a type clone's true or false argument is an instance of TrueClass or FalseClass.
module JB
  def self.ev(v)
    return "null" if v.nil?
    return "true" if v.is_a?(TrueClass)
    return "false" if v.is_a?(FalseClass)
    return v.to_s if v.is_a?(Integer)
    return (v - v == 0.0 ? v.to_s : "null") if v.is_a?(Float)
    return "[" + v.map { |e| ev(e) }.join(",") + "]" if v.is_a?(Array)
    "\"#{v}\""
  end
end
puts JB.ev(true)
puts JB.ev(false)
puts JB.ev(1)
puts JB.ev(1.5)
puts JB.ev("s")
puts JB.ev(nil)
puts JB.ev([1, true])
p true.is_a?(TrueClass), false.is_a?(FalseClass)

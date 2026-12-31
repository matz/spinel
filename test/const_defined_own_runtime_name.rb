class Base
  N = 1
end
class Child < Base; end
module Other
  DATA = nil
end

def own(k, name) = k.const_defined?(name, false)

[Base, Child, Other, Object, Float].each do |k|
  p [k, own(k, :N), own(k, "DATA"), own(k, :MISSING), own(k, :String), own(k, "DIG"), own(k, :Base)]
end

class Named
  def to_str = "N"
end

[Named.new, 123, nil].each do |name|
  p own(Base, name)
rescue TypeError => e
  p e.message
end

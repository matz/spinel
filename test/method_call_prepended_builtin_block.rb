module Stringifier
  def to_s = "prepended"
end

class Integer
  prepend Stringifier
end

m = 5.method(:to_s)
p m.call
p m.call { raise "unexpected yield" }

class WithPrepend
  prepend Enumerable
  def self.method_undefined(name)
    p name
  end
  def last_one = 1
  undef reduce, reduce, last_one
end

class NameError
  def self.new(*args)
    p :intercepted
    RuntimeError.new("override")
  end
end

begin
  module Twice
    def b = 1
    undef b, b
  end
rescue NameError => e
  p e.class
  p e.name
  p e.receiver == Twice
  p e.message
end

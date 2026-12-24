class StandardError
  def method_missing(name, *args) = [name, args]
  def helper = self == self.class.new(message)
end

p StandardError.new.zork(1)
begin
  raise ArgumentError, "q"
rescue => e
  p e.zork(2), e.message
end

x = StandardError.new("m")
p x.respond_to?(:zork), x.zork, x.respond_to?(:zork)

class Exception
  def ha = :a
end

class E < StandardError
  def go = self == self.class.new(message)
end

class F < ScriptError
  def go = (ha rescue :no)
end

class K < KeyError
  def go = ha
end

p E.new("bx").helper
p E.new("x").go
p E.new("y").class.new("z").message
p F.new.go
p K.new("k").go

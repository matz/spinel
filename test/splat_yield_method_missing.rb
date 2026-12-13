# The same yield can need method_missing, a real to_a, or no conversion.
class Proxy
  def method_missing(name, *args)
    return [7] if name == :to_a
    super
  end
end

class Direct < Proxy
  def to_a = [3]
end

class Declines
  def respond_to_missing?(name, priv = false) = false
  def method_missing(name, *args) = [8]
end

class Invalid
  def method_missing(name, *args) = 5
end

def spread = [*yield]
p spread { Proxy.new }
p spread { nil }

def reverse_sites = [*yield]
p reverse_sites { nil }
p reverse_sites { Direct.new }
p reverse_sites { puts "once"; Proxy.new }
p reverse_sites { Declines.new }.first.class
begin
  p reverse_sites { Invalid.new }
rescue TypeError => e
  p e.message
end

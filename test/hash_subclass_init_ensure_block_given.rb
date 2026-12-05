# A Hash subclass's initialize with begin/ensure that asks block_given?,
# constructed inside a method: the method around the constructor is no
# forced inline, which gcc refuses for a function that uses setjmp.
class H < Hash
  def initialize
    begin; self.default = 1; ensure; nil; end
    block_given?
  end
end
def t = H.new
t
p t[:x]

class W < Hash
  def initialize(src = nil)
    begin
      self.default = 2
      src.each { |k, v| self[k] = v } if src
    ensure
      nil
    end
    yield self if block_given?
  end
end

class Hash
  def wia = W.new(self)
end

def u
  x = { a: "a" }.wia
  x
end
p u
p u[:zz]
def v = W.new { |w| w[:b] = 3 }
p v
p :ok

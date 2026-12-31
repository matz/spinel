class Money
  def self.build(n) = n * 2
  class << self
    alias make build
  end
end
class Dear < Money
  def self.build(n) = n + 1
end

def capture(klass, name) = klass.method(name)
[Money, Dear].each do |klass|
  m = capture(klass, :make)
  p m.call(9), m.name, m.arity
  p capture(klass, :build).call(9)
end

class Plain; end
begin
  capture(Plain, :make)
rescue NameError => e
  p e.name
end

class Paper
  class << self
    def load(n) = n + 3
    alias_method :read, :load
  end
end
p capture(Paper, ["re", "ad"].join).call(4)

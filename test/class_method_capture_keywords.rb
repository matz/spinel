# A returned Method can bind a class method with keywords or an instance
# method taking a positional hash of the same name.
class Money
  def self.build(d, scale: 1) = d.to_i * scale
  def build(h) = h[:scale]
end

class Dear < Money
  def self.build(d, scale: 1) = super(d + 1, scale: scale)
end

module Tool
  def self.build(d) = "tool #{d}"
end

def capture(k) = k.method(:build)
p capture(Money).call("3", scale: 4)
p capture(Dear).call(1, scale: 5)
p capture(Tool).call(3)
p capture(Money.new).call({ scale: 9 })

class A
  def self.note(x, **options) = [x, options]
end
class B < A; end
def note(k) = k.method(:note)
[A, B].each { |k| p note(k).call(1, kind: :y) }

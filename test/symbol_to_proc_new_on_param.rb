class Box
  def initialize(f)
    p f.to_proc.call("ab")
  end
end

def make(klass, f) = klass.new(f)

Box.new(->(x) { x * 2 })
make(Box, :upcase)

class Box
  def initialize(f)
    p f.to_proc.call("ab")
  end

  def remake(f) = self.class.new(f)
end

class Crate < Box
  def initialize(f)
    p [:crate, f.to_proc.call("cd")]
  end
end

Box.new(->(x) { x * 2 }).remake(:upcase)
Crate.new(->(x) { x * 3 }).remake(:reverse)

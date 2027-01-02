class L
  def self.vp = Set.new(%w(b))
  def go = instance_exec(&B)
  B = proc { p self.class.vp.any? { |x| x == "b" } }
end
L.new.go

class Checks
  def self.items = Set.new(%w(a b))
  def run = instance_exec(&CHECK)
  CHECK = proc do
    p self.class.items.all? { |s| s.size == 1 }
    p self.class.items.none? { |s| s == "b" }
    p self.class.items.one? { |s| s == "a" }
  end
end
Checks.new.run

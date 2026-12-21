# A Class.new block that calls its own class method ahead of a later def
# (`me if c`) makes a class at each evaluation
def make = Class.new do
  def self.me = self
  me if ARGV.size > 99
  def who = self.class
end
a = make
b = make
p a.me == a, b.me == b, a.me == b
p a.new.who == a, b.new.who == b
def make2 = Class.new do
  def self.note = puts("note")
  note
  def x = 1
end
c = make2
d = make2
p c == d, c.new.x + d.new.x

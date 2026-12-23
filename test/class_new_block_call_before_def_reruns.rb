# A Class.new block with a receiverless call ahead of a def, in a method
# run twice: each run makes a class of its own.
def make = Class.new do
  def self.me = self
  me if ARGV.size > 99
  def who = self.class
end
a = make
b = make
p a.me == a, b.me == b, a.me == b
p a.new.who == a

def helper = 1
def make2 = Class.new do
  helper
  def who = 1
end
p make2 == make2

class K
end
def mk = Class.new(K) { mk(1) if ARGV.size > 99; def v = 1 }
p K.subclasses.size

def probe(k = self.class) = k
def mk3 = Class.new do
  probe
  def who = 1
end
p mk3 == mk3

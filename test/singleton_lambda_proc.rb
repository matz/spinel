# A singleton `lambda` or `proc` of the program's answers a receiverless
# call whose self is that class (its own, a parent's, one in `class << self`,
# a define_singleton_method's or an alias's), not Kernel's; a self with no
# such method still gets Kernel's.
class Q
  def self.lambda(&b) = [:mine, b.call]
  def self.proc(&b) = [:own, b.call]
  def self.go = lambda { 1 }
  def self.go2 = proc { 2 }
end
p Q.go, Q.go2

class P
  def self.lambda(&b) = [:parent, b.call]
  def self.proc(&b) = [:pown, b.call]
end
class C < P
  def self.go = lambda { 3 }
  def self.go2 = proc { 4 }
end
p C.go, C.go2

class S
  class << self
    def lambda(&b) = [:sing, b.call]
    def proc(&b) = [:sown, b.call]
    def go = lambda { 5 }
    def go2 = proc { 6 }
  end
end
p S.go, S.go2

class D
  define_singleton_method(:lambda) { |&b| [:dsm, b.call] }
  def self.go = lambda { 7 }
end
p D.go

class A
  def self.mine(&b) = [:alias, b.call]
  class << self
    alias lambda mine
  end
  def self.go = lambda { 8 }
end
p A.go

class T
  def self.proc(&b) = [:sym, b.call(9)]
  def self.go = proc(&:to_s)
end
p T.go

class R
  def go = lambda { 10 }
  def go2 = proc { 11 }
end
p R.new.go.call, R.new.go2.call
p lambda { 12 }.call, proc { 13 }.call

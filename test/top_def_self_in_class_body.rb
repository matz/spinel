# A top-level method called in a class or module body, or captured there or
# in a class method, runs with that class or module as self, as it runs on
# any other receiver.

def who = self.inspect
def tag(x) = "#{self.inspect}:#{x}"
def yl = yield(self.inspect)

module M
  X = who
  Y = tag(1)
end

class Outer
  class Inner
    Z = who
  end
  W = [1].map { who }
  V = yl { |s| s + "!" }
  Q = method(:tag).call(2)
  T = __send__(:tag, 3)
  U = send(:who)
  def self.cm = method(:who).call
  def self.cm2 = [who, tag(:c)]
end

p M::X, M::Y, Outer::Inner::Z, Outer::W, Outer::V, Outer::Q, Outer::T, Outer::U
p Outer.cm, Outer.cm2
p who, tag(0)

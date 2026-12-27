# A class or a module handed as a block (`&K`) converts through its own to_proc.
module Conv
  def to_proc = ->(x) { "#{name}:#{x}" }
end
class A; extend Conv; end
class B < A; end
module Q
  def self.to_proc
    puts "once"
    ->(x) { x.to_s }
  end
end
module In; class D; def self.to_proc = method(:new).to_proc; def initialize(v) = @v = v; attr_reader :v; end; end
p [1].map(&A), [2].map(&B)
p [1, 2, 3].map(&Q)
p [4].map(&In::D).map(&:v)
def tail(&b) = [7].map(&b)
p tail(&Q)
class Z
  def self.to_proc = 5
end
begin
  p [1].map(&Z)
rescue TypeError => e
  p e.message
end
def self_conv(k) = k.nil? ? 0 : [1].sum(&k)
class W; private_class_method def self.to_proc = ->(x) { x + 9 }; end
p [1].map(&W)
p self_conv(W)
n = nil
p n&.map(&Q)
class K
  def self.to_proc = ->(x) { x * 2 }
end
class L
  def self.to_proc = ->(x) { x * 3 }
end
class None; end
def ap(k) = [1, 2].map(&k)
p ap(K), ap(L)
begin; ap(None); rescue TypeError => e; p e.message; end
begin; ap(String); rescue TypeError => e; p e.message; end
def y(v) = yield(v)
p y(2, &K)
p [1, 2].select(&K), proc(&K).call(4)
module Y
  def self.to_proc = nil
end
begin
  p [1].map(&Y)
rescue TypeError => e
  p e.message
end

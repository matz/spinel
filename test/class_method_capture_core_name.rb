# `A.method(:zip)`: a name only another core class's instances have is no method of a class.
class A
  def self.hi = 1
end
class Walk
  extend Enumerable
  def self.each = yield(3)
end
class Order
  class << self
    include Comparable
    def <=>(other) = 0
  end
end
class List < Array; end
class Failure < StandardError; end
class Worse < Failure; end
class Code < Encoding; end
Pair = Struct.new(:a, :b)

def try
  yield.name
rescue NameError => e
  [e.class, e.message, e.name]
end

p try { A.method(:zip) }
p try { A.public_method(:push) }
p try { A.method(:upcase) }
p try { A.method(:+) }
p try { A.method(:now) }
p try { Walk.method(:push) }

# the names a class does have
p A.method(:hi).call, A.method(:name).call, A.method(:<).call(Object)
p Walk.method(:zip).name, Walk.method(:map).name
p Order.method(:clamp).name, Order.method(:between?).name
p List.method(:try_convert).name, List.method(:[]).name
p A.method(:puts).name, A.method(:define_method).name, A.method(:allocate).name
p Failure.method(:exception).name, Worse.method(:exception).name, Worse.public_method(:to_tty?).name
p Code.method(:find).name, Code.method(:default_external).name
p Pair.method(:members).name

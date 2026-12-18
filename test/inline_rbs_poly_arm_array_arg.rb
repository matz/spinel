# A boxed receiver's dispatch into a method whose inline RBS pins its
# parameter to Array[Integer], given an Array inference left general: the arm
# converts the argument, as a direct call does, instead of being dropped and
# raising NoMethodError on a receiver that defines the method.
class Base
  #: (Array[Integer]) -> Integer
  def take(kinds)
    kinds.sum
  end
end

class A < Base; end
class B < Base; end

def kinds_of(raw)
  out = []
  raw.each { |k| out << k }
  out
end

raw = [1, 2]
raw << "x" if raw.empty?
[A.new, B.new].each { |r| p r.take(kinds_of(raw)) }

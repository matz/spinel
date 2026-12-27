# A boxed Proc runs the builtin call until `class Proc; def call` has run, and the program's from there on.
class Other
  def call(a) = [:other, a]
end

boxed = [proc { |a = 0| [:block, a] }, 3][0]
beside = [Other.new, proc { |a| [:beside, a] }]
two = [2]
p boxed.call(1), boxed.(1), boxed.public_send(:call, 1)
p boxed.call(*two)
beside.each { |x| p x.call(3) }

class Proc
  def call(*a) = [:own, a]
end

p boxed.call(1), boxed.(1), boxed.send(:call, 1), boxed.public_send(:call, 1)
beside.each { |x| p x.call(3) }
known = lambda { |a = 0| [:block, a] }
p known.call(2), known.public_send(:call, 2), known.__send__(:call)

def give = yield(5)
p give { |v| [:block, v] }
p [6].map(&boxed)

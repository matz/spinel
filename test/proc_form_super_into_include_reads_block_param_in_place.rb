# A super from a method's proc form (its `&b` a proc reads, so a call runs
# the clone) into an included module's method whose `&b` only a block run in
# place reads: the super runs that method's clone, which is written though no
# call of the method's own needs it. Two modules deep, the next one's too.
module M
  def run(n, &b)
    yield n
    [1].each { b.call(n + 1) }
    :m
  end
end
module N
  def run(n, &b)
    yield n * 2
    [1].each { b.call(n + 2) }
    super
  end
end
class A
  include M
  include N
  def run(n, &b)
    yield n * 10
    pr = proc { b.call(n + 100) }
    pr.call
    super
  end
end
p A.new.run(1) { |v| p v }

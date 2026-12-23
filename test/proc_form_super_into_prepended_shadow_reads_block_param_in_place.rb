# A prepended module's method whose `&b` a proc reads (its proc form runs)
# supers into the class's own method, whose `&b` only a block run in place
# reads: the super runs that method's clone, which is written though no call
# of the method's own needs it.
module P
  def run(n, &b)
    yield n * 5
    pr = proc { b.call(n + 50) }
    pr.call
    super
  end
end
class Z
  def run(n, &b)
    yield n
    [1].each { b.call(n + 1) }
    :z
  end
  prepend P
end
p Z.new.run(1) { |v| p v }

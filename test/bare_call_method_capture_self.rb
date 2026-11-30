# A Method made of a subclass's object runs, through super_method, the
# superclass's method with that object as self: a bare call in it finds the
# subclass's override, as CRuby does.
class McA
  def run = hook
  def hook = :a
end
class McB < McA
  def run = :b
  def hook = :bh
end
p McB.new.method(:run).super_method.call
p McB.new.public_method(:run).super_method.call
p McA.new.run, McB.new.run

# The superclass constant T is given another class through send(:const_set)
# before the reopening: only the run knows which class T holds.
class S; end
class U; end
T = S
Object.send(:const_set, :T, U)
class C < S; end
class C < T
  def x = 1
end
p C.new.respond_to?(:x)

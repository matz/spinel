# warn writes an object by the program's own to_s, as puts does, where
# nothing else in the program calls to_s.
$stderr = $stdout

class A
  def to_s = "A"
end
warn A.new
warn [A.new, [A.new]]
warn A.new, 1, A.new

module Named
  def to_s = "included"
end
class B
  include Named
end
warn B.new

class C
end
C.prepend(Named)
warn C.new

class D
  def to_s(a = "D") = a * 2
end
x = [D.new, 1]
x.each { |o| warn o }

Warning[:experimental] = true
warn(A.new, category: :experimental)

class Quiet
  def to_s = raise("not called")
end
$VERBOSE = nil
warn Quiet.new
$VERBOSE = false
warn "done"

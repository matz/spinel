# A signature may give a parameter the general Array (`Array[untyped]`)
# where another class's method of the same name takes the typed Array its
# callers pass. Called on a mix of both classes, each element still reaches
# its own method: the argument is rebuilt as the general Array for the
# signed one, as a direct call rebuilds it.
class A
  def reset(arr = nil)
    @v = arr
    self
  end

  def name = "A#{@v.size}"
end

class B
  #: (?Array[untyped]?) -> B
  def reset(arr = nil)
    @v = arr
    self
  end

  def name = "B#{@v.size}"
end

class C
  def label(words) = "C:#{words.join(",")}"
end

class D
  #: (Array[untyped]) -> String
  def label(words) = "D:#{words.join(",")}"
end

# A pinned caller still needs the conversion after inference widens
# unpinned arguments to the parameter's kind.
#: (Array[String]) -> void
def show(words)
  [C.new, D.new].each { |o| puts o.label(words) }
end

x = [1, 2]
[A.new, B.new].each { |o| puts o.reset(x).name }
show(["s", "t"])
p x

# Only extra defaults here. The supplied n keeps bump from running.
class E
  def read(arr, n) = arr.size
end

class F
  #: (Array[untyped], ?Integer, ?Integer) -> Integer
  def read(arr, n = bump, extra = 0)
    record(n)
    arr.size
  end
  def record(n)
    $log << n
  end
  def bump
    $x << 3
    0
  end
end

#: (Array[Integer]) -> void
def check(x)
  $x = x
  [E.new, F.new].each { |o| p o.read(x, 1) }
end
$log = []
check([1])
p $log

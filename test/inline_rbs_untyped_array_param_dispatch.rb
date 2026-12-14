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

x = [1, 2]
[A.new, B.new].each { |o| puts o.reset(x).name }
[C.new, D.new].each { |o| puts o.label(["s", "t"]) }
p x

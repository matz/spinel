class Source
  def to_a
    p :convert
    [1, 2]
  end
end
class Parent
  def run(*xs)
    p xs
  end
end
class Child < Parent
  def run
    obj = ARGV.empty? ? Source.new : [2]
    super(*obj, &(p(["a"]); nil))
  end
end
Child.new.run

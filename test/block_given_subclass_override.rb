# A subclass that defines or undefines block_given? changes the answer of a
# method its superclass wrote, and no other object's.
class A
  def ask = block_given?
  def render
    return "plain" unless block_given?
    yield 1
  end
end
class B < A
  undef_method :block_given?
end
class C < A
  def block_given? = :c
end
p A.new.ask, A.new.ask { }, C.new.ask, C.new.ask { }
begin
  p B.new.ask
rescue NoMethodError => e
  p e.name
end
p A.new.render, A.new.render { |x| x + 1 }
begin
  p C.new.render
rescue LocalJumpError => e
  puts e.message
end

class J
  def ask = block_given?
end
j = J.new
p j.ask
def j.block_given? = :single
p j.ask, J.new.ask

# a class's own false is no guard of the block
class Never
  def block_given? = false
  def guard
    return "plain" unless block_given?
    yield 1
  end
  def branch
    if block_given?
      yield 1
    else
      "plain"
    end
  end
end
p Never.new.guard { |x| x + 1 }, Never.new.branch { |x| x + 1 }

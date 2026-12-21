# Removing the nearest visibility entry exposes the next owner.
class A
  def foo = :a
end
class B < A
  private :foo
end
class C < B
  public :foo
end
k = ARGV.empty? ? C : A
read = -> { k.instance_method(:foo) }
saved = read.call
p saved.owner
class C
  remove_method :foo
end
p read.call.owner
p saved.owner
class B
  remove_method :foo
end
p read.call.owner
p saved.owner

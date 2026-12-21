class A
  def foo = :parent
end
class B < A
  private :foo
end
k = ARGV.empty? ? B : A
read = -> { k.instance_method(:foo) }
saved = read.call
p read.call.owner
class B
  remove_method :foo
end
p read.call.owner
p saved.owner, saved.bind_call(B.new)

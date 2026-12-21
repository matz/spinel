# A change of visibility owns an entry but still forwards to the
# inherited body. Repeating the inherited visibility adds no entry.
class A
  def foo = :parent
  def bar = :other
end
class B < A
  private :foo
  public :bar
end
class C < B
end
k = ARGV.empty? ? C : A
read = -> { k.instance_method(:foo) }
other = -> { k.instance_method(:bar) }
saved = read.call
begin
  p saved.bind(A.new).owner
rescue TypeError => e
  p e.message
end
p saved.bind(C.new).call
p saved.owner, saved.bind_call(C.new), other.call.owner
class B
  def foo = :child
  def bar = :new
end
p read.call.owner, read.call.bind_call(C.new), other.call.owner
p saved.owner, saved.bind_call(C.new)

# bind checks the saved owner. bind_call can use an identical live
# entry directly, but must recheck the owner once that entry changes.
begin
  p saved.bind(A.new).owner
rescue TypeError => e
  p e.message
end
p saved.bind(B.new).owner, saved.bind(C.new).call
run = -> {
  begin
    p saved.bind_call(A.new)
  rescue TypeError => e
    p e.message
  end
}
run.call
class A
  def foo = :replacement
end
run.call
p saved.bind_call(B.new)

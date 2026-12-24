class Foo
  def push(*a, **k) = (@r ||= []).push(*a, **k)
end
def fwd(arr, *a, **k, &b) = arr.push(*a, **k, &b)
p fwd([], 1, 2)
p fwd([], 1, x: 2)

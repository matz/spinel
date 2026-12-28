# Array#to_ary leaves its block unused, on a receiver only the run tells too
def conv(r, x) = r.to_ary(&x)
def size(r, x)
  a = r.to_ary(&x)
  a.size + 1
end
[proc { 1 }, nil, 5].each do |x|
  [nil, 3, { a: 1 }, [1, "a"], [1, 2]].each do |r|
    p((conv(r, x) rescue $!.class), (size(r, x) rescue $!.class))
  end
end
def pass(r, n, x) = r.send(n, *[], &x)
[proc { |*a| [1, a] }].each do |x|
  [nil, 3, { a: 1 }].each { |r| %i[flat_map to_a].each { |n| p((pass(r, n, x) rescue $!.class)) } }
end

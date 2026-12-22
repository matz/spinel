# A define_singleton_method of the program's own that main answers runs in
# place of the builtin's at the top level: the call is a call like any
# other, whose effects happen, and it defines nothing unless it does.
def define_singleton_method(name, &blk)
  puts "own definer: #{name}"
  blk.call(name)
end

r = define_singleton_method(:m) { |n| "ran for #{n}" }
p r
self.define_singleton_method(:kw) { |n, k: 1| [n, k] }
begin
  m
rescue NameError => e
  p e.class
end

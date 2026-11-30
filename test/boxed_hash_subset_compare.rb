# Hash#<, <=, > and >= on a Hash held in a boxed slot are the subset and
# superset tests; another kind of argument is a TypeError.
h = { a: 1, b: 2 }
h = nil if ARGV.size > 99
p h > { a: 1 }
p h >= h
p h < h
p h <= { a: 1, b: 2, c: 3 }
begin
  p h < 1
rescue TypeError => e
  p e.message
end

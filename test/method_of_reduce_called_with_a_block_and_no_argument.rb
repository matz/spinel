# A Method of a builtin taking a splat of what its calls pass splits the
# call by the splat's length. With the Method's block given, the counts
# are the ones the name takes with a block: `m.call { }` of a Method of
# reduce takes no argument, where its arms were the blockless counts and
# a call with none raised ArgumentError.
a = [1, 2, 3]
m = a.method(:reduce)
p m.call(10) { |s, x| s + x }
p m.call { |s, x| s + x }
p m.call(:+)
p m.call(2, :*)
begin
  m.call
rescue ArgumentError => e
  p e.message
end
# a name that takes an argument beside a block keeps that count
c = [1, 2, 2, 3].method(:count)
p c.call(2) { |x| x > 1 }
p c.call { |x| x > 1 }

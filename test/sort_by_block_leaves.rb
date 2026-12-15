# A sort_by block whose tail leaves it (break or return) answers what the
# jump carries, as CRuby does: the first element's block runs it.
a = [1, 2]
p a.sort_by { |x| break :sb }
p a.sort_by { break }
p a.sort_by { |x| x }
b = %w[b a]
p b.sort_by { |s| break s.upcase }
p [3, 1].sort_by! { |x| break :bang } rescue p $!
p a.sort_by { |x| break x if x == 2; -x }
def m(a) = a.sort_by { |x| return [:ret, x] }
p m([5, 6])
def m2(a)
  a.sort_by! { |x| return x * 2 }
  :no
end
p m2([4, 1])

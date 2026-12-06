# A Range whose ends are the answers of methods that return an element of
# a mixed Array is a Range of what the ends hold at run time: of Strings,
# or of Integers, in every --int-overflow mode.
arr = [1, "b", "e", 4]
def lo(a) = a[1]
def hi(a) = a[2]
def first_num(a) = a[0]
def last_num(a)
  return a[3] if a.size > 3
  a[0]
end
def via(a) = hi(a)
p((lo(arr)..hi(arr)).to_a)
p((lo(arr)...via(arr)).to_a)
r = first_num(arr)..last_num(arr)
p r, r.to_a, r.sum

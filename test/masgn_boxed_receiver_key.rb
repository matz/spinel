# A multiple assignment's index target on a receiver held boxed (a method
# that answers a Hash or an Integer) took the key as an Integer index, as
# for an Array: a key of another class raised "no implicit conversion of
# Array into Integer" before the store. It goes in boxed, and the store
# dispatches on the receiver's class.
$gh = {[1] => 0}
def gr(n)
  n > 5 ? 3 : $gh
end
gr(1)[[1]], x = 10, 20
p $gh, x

h = [1].size > 0 ? {"a" => 1} : [0]
h["b"], n = 5, 6
p h, n
h[:s], (k, j) = 1, [2, 3]
p h, k, j
*h[:t], m = 1, 2, 3
p h, m
h[1.5], y = 7, 8
p h, y

a = [1].size > 0 ? [0, 0] : {}
a[1], n = 7, 8
p a
a[1.0], n = 9, 10
p a

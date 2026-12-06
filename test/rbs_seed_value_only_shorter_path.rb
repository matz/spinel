# Shorter path re-explores a shared method that first hit the depth cap on a
# longer path: `(c7 || mid)` visits `mid` at depth 8 (capping on `leaf` at
# depth 9) and then visits `mid` directly at depth 1 (proving `true`). A naive
# depth-unaware cache would poison `mid` as false and reject `top`'s signature.
def leaf = true
def mid = leaf
def c1 = mid
def c2 = c1
def c3 = c2
def c4 = c3
def c5 = c4
def c6 = c5
def c7 = c6

#: () -> String
def top
  (c7 || mid) && "ok"
end

p top

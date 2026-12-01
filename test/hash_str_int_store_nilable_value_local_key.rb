# A store into a String-keyed Integer Hash, keyed by a String local or
# parameter, of a value that may be nil (an element read): the value is
# held as the oint the store takes
def f(a)
  h = {"a" => 1}
  k = "b"
  h[k] = a[0]
  h
end
p f([3])

def g(h, k) = (h[k] = [3][0]; h)
p g({"a" => 1}, "c")

def m(k)
  h = {"a" => 1}
  h[k] = [3].first
  h[k + "2"] = [3].last
  h[k + "3"] = [3][5]
  h[k + "4"] = {"x" => 3}["x"]
  h.store(k + "5", [4][0])
  h
end
p m("q")

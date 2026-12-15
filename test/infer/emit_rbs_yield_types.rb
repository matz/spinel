# --emit-rbs writes the types a method yields as its block's parameters, and
# where the method answers its block's value and the call sites' blocks
# answer different types, the return is untyped rather than the first
# site's type.
def run_twice
  yield 1
  yield 2
end
def pair(h)
  h.each { |k, v| yield k, v }
end
def same
  yield 3
end
p run_twice { |x| x * 10 }
p run_twice { |x| x.to_s }.upcase
pair({"a" => 1}) { |k, v| p [k, v] }
p same { |x| x + 1 }
p same { |x| x + 2 }
def optional
  yield 1, "s", 3
  yield nil, nil, 4
end
def search(a)
  yield a.index(1), $!
end
optional { |i, s, n| p n }
search([2]) { |i, err| p i, err }

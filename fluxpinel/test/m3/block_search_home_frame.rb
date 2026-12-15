# A search in a block or a lambda keeps $~ in the method that wrote it,
# also when that method has no search of its own

def make(pat, &unused)
  -> { "abc".index(pat); $1 }
end
def invoke(l)
  "z" =~ /(z)/
  l.call
end
def outer
  "q" =~ /(q)/
  l = make(/(b)/)
  invoke(l)
  $1
end
p outer

def with_inner(s, pat)
  [1].each { s.index(pat) }
  yield
end
"x" =~ /x/
with_inner("b", /(b)/) { "z" =~ /(z)/ }
p $~[0], $1
def m2(pat)
  r = [1].map { "abc".index(pat); $1 }
  [r, $1]
end
"t" =~ /(t)/
p m2(/(c)/), $1

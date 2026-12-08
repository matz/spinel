# A local a named-capture match defines, read or written inside a lambda
# that captures it: the match writes the captured local's cell.
if /(?<a>x)(?<b>y)?/ =~ "x"
  -> { p a }.call
  -> { p b }.call
end

/(?<c>q)/ =~ "q"
f = -> { c }
p f.call
/(?<c>q)/ =~ "zzz"
p f.call

z = "old"
-> { /(?<z>w+)/ =~ "www" }.call
p z
g = -> { /(?<z>w+)/ =~ "none" }
g.call
p z

def m(s)
  if /(?<n>\d+)/ =~ s
    [1, 2].map { |i| n * i }
  end
end
p m("ab12")
p m("ab")

# `case x when nil` with x holding a Class (a local, a parameter given one, a
# nil-defaulted parameter): the Class's own nil test. The C compared the
# Class struct with 0 and did not build.
x = String
case x
when nil then puts "nil"
else puts "set"
end
def f(x = nil) = (case x when nil then 1 else 2 end)
p f(String)
p f

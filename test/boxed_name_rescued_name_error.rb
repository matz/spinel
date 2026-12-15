# #name on a boxed value that holds a rescued NameError or NoMethodError, in a
# program that names neither class: the call was typed as a String (a class's
# name) and raised NoMethodError from the exception.
def f(x)
  x.zork
rescue => e
  e
end
v = [f(1), 2, "s"]
e = v[0]
p e.name
p e.class
def g(x)
  x.zork
rescue
  $!
end
w = [g(1), String]
p w[0].name, w[1].name
puts w[1].name + "!"
Std = StandardError
def h(x)
  x.zork
rescue Std => e
  e
end
p [h(1), 3][0].name
def i(x)
  Integer(x)
rescue ArgumentError, TypeError => e
  e
end
p [i("z"), 3][0].class

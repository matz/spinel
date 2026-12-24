# an empty container no use has typed is a value: a yield's, a try_convert's answer, a condition
def r
  v = yield
  v
rescue => e
  [e.class, e.message]
end
p r { Array[] }
p r { Array.new }
p r { Hash.new }
p r { [] }
p r { {} }
p r { Hash.try_convert({}) }
p r { Array.try_convert([]) }
p Array[], Hash.try_convert({}), Array.try_convert(Array.new)
h = r { Hash.new }
h[:a] = 1
p h
p(Array.new ? 9 : 0)
p(Array[] ? 9 : 0)
p(Hash.new ? 9 : 0)
p([] ? 9 : 0)
p({} ? 9 : 0)
p(!Array.new)
if Array.new then p :then else p :else end

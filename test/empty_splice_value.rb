# spinel: gc-stress
ints = [1, 2, 3, 4]
rest = ints[1, 2] = []
p rest
rest << "new"
p rest
p ints

floats = [1.0, 2.0, 3.0]
p(floats[1..2] = [])
p floats

def remove_first(a)
  a[0, 1] = []
end

def remove_tail(a)
  a[1..] = []
end

words = ["a", "b", "c"]
p remove_first(words)
p words
p remove_tail(words)
p words

class Index
  def to_int
    GC.start
    1
  end
end

values = [1, 2, 3]
result = values[Index.new, 1] = []
result << "kept"
p result
p values

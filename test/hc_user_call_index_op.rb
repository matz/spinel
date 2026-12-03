# `h[i] += f(h)` where f changes h: the update reads the element ahead of
# f, as CRuby does, and stores after f has run, into the Array as f left
# it, never past an end f moved.
#: (Array[Float] h) -> Float
def drain(h)
  h.pop
  1.0
end

#: (Array[Float] h) -> Float
def clear_all(h)
  h.clear
  1.0
end

#: (Array[Float] h) -> Float
def acc(h)
  i = 0
  while i < 2
    h[i] += drain(h)
    i += 1
  end
  h.sum
end

#: (Array[Float] h) -> Array[Float]
def refill(h)
  i = 0
  while i < 1
    h[i] += clear_all(h)
    i += 1
  end
  h
end

p acc([1.0, 2.0, 3.0, 4.0])
p refill([1.0, 2.0, 3.0])

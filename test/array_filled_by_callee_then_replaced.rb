# An empty [] one helper pushes Integers into and another replaces with
# Strings holds the Strings.
def add(list)
  list << 1
end

def swap(list)
  list.replace(["s"])
end

xs = []
add(xs)
swap(xs)
p xs

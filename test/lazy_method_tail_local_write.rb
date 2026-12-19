# A method whose last statement writes a lazy chain to a local (or
# writes it and then reads the local) answers the chain, as a method
# whose body is the chain itself does.
def lz
  x = [1, 2, 3].lazy
end
p lz.first

def lz2
  x = [1, 2, 3].lazy.map { |v| v * 2 }
end
p lz2.first(2)

def lz3
  x = (1..Float::INFINITY).lazy.select(&:even?)
  x
end
p lz3.first(3)

def lz4
  x = [1, 2, 3].lazy
end
p lz4.class
p lz4.map { |v| v + 1 }.to_a

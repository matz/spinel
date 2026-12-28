# A class value that is Array or Hash, indexed with [], runs the program's
# own Array.[] or Hash.[] where the program defines one.
class Array
  def self.[](*a) = "own a #{a}"
end
k = [Array, 3].first
p k[5]
p Array[7]
ks = [Array, Hash, 6]
ks.each { |x| p x[1, 2] }

# a def that runs after a call leaves that call to the builtin
h = [Hash, 3].first
p h[1, 2]
class Hash
  class << self
    def [](*a) = "own h #{a}"
  end
end
p h[5]
p Hash[7]
[Array, Hash, 4].each { |x| p x[1] }
def look(x) = x[7]
p look(Array), look(Hash)
v = { a: Array }
p v[:a][3]
p [Array].map { |x| x[4] }

# a subclass's own [] leaves Array's alone
class MyA < Array
  def self.[](*a) = "mya #{a}"
end
[MyA, Array].each { |x| p x[1, 2] }

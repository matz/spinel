# A top-level `def catch` takes the program's bare calls of the name, with and
# without a block; Kernel.catch is still Kernel's.
def catch(*a)
  return [:own, a, false] unless block_given?
  [:own, a, yield(2)]
end

p catch(:y)
p catch(:x) { |n| n + 1 }
x = catch(:z) { 1 }
p x
pr = proc { |n| n * 5 }
p catch(:w, &pr)
p [1, 2].map { |i| catch(i) }
p self.send(:catch, 3)

def inside = catch(:d) { 4 }
p inside

class K
  def t = catch(:k) { 5 }
end
p K.new.t

p Kernel.catch(:x) { throw :x, 3 }

# A parameter default that reads its own parameter sees nil, also when
# Spinel runs the default inside the method.
def greet(name = name || "anon", loud = block_given?) = "hi #{name} #{loud}"
puts greet
puts greet("bob")
puts(greet { })

def bump(v = v.to_i + 1, w = block_given?) = v + 1
p bump
p bump(10)

def first(list = list || [], n = (return :none if list.nil?; list.size)) = "#{list.inspect} #{n.inspect}"
puts first
puts first([1, 2])

def kw(a: a.inspect, b: (return :early if a.nil?; a)) = [a, b]
p kw
p kw(a: 5)

def blk(x = [1].map { x.inspect }.first, y = block_given?) = [x, y]
p blk
p blk(3) { }

def flag(seen = (marker = true; seen.nil?)) = [seen, marker]
p flag
p flag(:given)

def early(a = a || 7, b = (return [a, :ret]; 1)) = [a, b]
p early
p early(2, 3)

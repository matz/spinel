# a block call with &. leaves an endless Enumerator or a Range as the plain
# call does

p([3, 1].cycle&.map { |x| break x })
p([3, 1].cycle&.with_index(1) { |x, i| break [x, i] if i == 4 })
p([3, 1].cycle&.select { |x| break x })
p([3, 1].cycle&.inject { |a, x| break a })
p([3, 1].cycle&.each_with_object([]) { |x, a| break x })
p([3, 1].cycle&.uniq { |x| break x })
p((1..)&.map { |x| break x if x > 3 })

r = (1..3)
p(r&.each_slice(2) { |a| break a }, r&.each_cons(2) { break 9 }, r&.step(2) { break 8 })
p(("a".."c")&.each_slice(2) { |a| break a })
p(r&.map { |x| x + 1 }, r&.count(1))

w = [3, 1].each
p w&.include?(1), w&.any?(3), w&.none?, w&.member?(5)

def walk(e) = e&.map { |x| x + 1 }
p walk([1, 2].each), walk(nil)
def source = (puts "source"; [5, 6].each)
p(source&.select { |x| x > 5 })

# a Range that ends in nil, or has no end
def made = (1..)
p made&.each_slice(2) { |x| break x }, made&.each_cons(2) { |x| break x }, made&.step(2) { |x| break x }
last = nil
held = (1..last)
p held&.uniq { |x| break x if x > 3; x }

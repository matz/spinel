# A call without arguments passes its block to the version of a Numeric method that it runs.
def run(x) = x.two { |y| y }
def pass(x, &b) = x.two(&b)
def sym(x) = x.two(&:to_s)
def brk(x) = x.two { |y| break y + 5 }
def bare(x) = x.two

class Numeric
  def two = block_given? ? yield(1) : 0
end
p run(4), run(2.5), run(3r)
p pass(4) { |y| y + 1 }
p sym(4), brk(4), bare(4)

class Numeric
  def two(&b) = b ? b.call(8) : nil
end
p run(4), run(2.5), run(3r)
p pass(4) { |y| y + 1 }
p sym(4), brk(4), bare(4)

class Numeric
  def two = 77
end
p run(4), run(2.5), run(3r)
p pass(4) { |y| y + 1 }
p sym(4), brk(4), bare(4)

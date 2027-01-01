# A Symbol that arrives through a rest parameter answers to_proc, as one of an
# ordinary parameter does.
def classes(*fs) = fs.map { |f| f.to_proc.class }
p classes(:to_s, ->(x) { x })

def pipe(*fs) = fs.map { |f| f.to_proc }.reduce { |f, g| f >> g }
p pipe(:succ, ->(x) { x * 2 }, :to_s).call(3)

def after(list, *fs) = fs.map { |f| list.map(&f) }
p after([1, 2], :pred, ->(x) { x + 10 })

def before(*fs, v) = fs.map { |f| f.to_proc.call(v) }
p before(:abs, ->(x) { x - 1 }, -4)

def each_way(v, *fs)
  out = []
  fs.each { |f| out << f.to_proc.call(v) }
  out
end
given = [:upcase, ->(s) { s + "!" }]
p each_way("a", *given)
p each_way("b", :capitalize, *given)

def second(v, *fs) = fs[1].to_proc.call(v)
p second("abc", ->(s) { s }, :reverse)

class Chain
  def initialize(*steps)
    @steps = steps
  end

  def run(v) = @steps.inject(v) { |a, s| s.to_proc.call(a) }
end
p Chain.new(:strip, ->(s) { s + "?" }, :swapcase).run(" Hi ")

# the parameter after it, and a lambda's or a block's own
def last_one(*vs, f) = vs.map(&f) << f.to_proc.call(vs[0])
p last_one(1, 2, :succ)
p last_one(1, 2, ->(x) { x * 5 })

run = ->(v, *fs) { fs.map { |f| f.to_proc.call(v) } }
p run.call(3, :pred, ->(x) { x * 3 })

def handing = yield("q", :upcase, ->(s) { s * 2 })
p(handing { |v, *fs| fs.map { |f| f.to_proc.call(v) } })

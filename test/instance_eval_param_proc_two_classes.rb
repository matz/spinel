# instance_eval / instance_exec of a proc a method takes as a parameter,
# on a receiver that is an object of one of several classes: the proc runs
# with the receiver as self, whichever class it is.
class Cat
  def initialize = @v = 10
  def nm = "cat"
end
class Dog
  def initialize = @v = 20
  def nm = "dog"
end

def run(o, pr) = o.instance_eval(&pr)
def run_with(o, pr) = o.instance_exec(3, &pr)
def run_kw(o, pr:) = o.instance_eval(&pr)

run(Cat.new, proc { p 1 })
run(Dog.new, proc { p 2 })
p run(Cat.new, proc { nm })
p run(Dog.new, proc { [nm, @v, self.class] })
p run_with(Cat.new, proc { |x| [nm, x + @v] })
p run_with(Dog.new, proc { |x| nm * x })
p run_kw(Cat.new, pr: proc { nm.upcase })
p run_kw(Dog.new, pr: lambda { |_| @v + 1 })

# the proc writes an ivar of the receiver and a local of its maker
n = 0
c = Cat.new
run(c, proc { @v += 5; n += 1 })
run(Dog.new, proc { n += @v })
p [c.instance_variable_get(:@v), n]

# the receiver passed on to the proc as instance_eval's argument
p run(Dog.new, proc { |me| me.nm + nm })

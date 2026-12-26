# A Proc made of a Symbol whose name the run gives (`&name.to_sym`,
# `s.to_proc`, `&s` of a local) calls the method of that name: a method
# reached only that way runs, and its calls meet the versions of the time.
def add(list)
  list
end

def never_called
  def add(a0) = -1
end

class W
  attr_reader :xs

  def initialize
    @xs = []
  end

  def leak = add(@xs)
end

w = W.new
name = "le" + "ak"
[w].map(&name.to_sym)[0] << "s"
p w.xs

pr = name.to_sym.to_proc
pr.call(w) << "t"
p w.xs

s = ARGV.size > 99 ? :xs : :leak
[w].each(&s)
[w].map(&s)[0] << "u"
p w.xs

def forward(obj, &b) = [obj].map(&b)
forward(w, &name.to_sym)[0] << "v"
p w.xs

def add(a0) = [:late]
p pr.call(w), [w].map(&s)

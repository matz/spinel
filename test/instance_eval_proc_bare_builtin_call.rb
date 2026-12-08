# A Proc that instance_eval / instance_exec binds to a String or an Array at
# run time (held in a local, read out of an Array, a positional parameter):
# a receiverless call to a builtin's method in it (`size`, `reverse`) is the
# bound receiver's, as `self.size` is. It raised NameError for the name on
# main. Called as written, the Proc answers as it did: main's NameError for
# a bare name, NoMethodError for one with arguments, the top-level def of
# the name where there is one.
class String
  def ev(b) = instance_eval(&b)
end
class Foo
  def title = "t"
end
def run(o, pr) = o.instance_eval(&pr)

p "abc".ev(proc { reverse })
p "abc".ev(proc { center(7, "*") })
p "abc".ev(proc { size + 1 })
p "abc".ev(proc { chars.map { |c| c * 2 } })

prs = [proc { title }, proc { size }, proc { first(2) }]
p run(Foo.new, prs[0])
p run("abc", prs[1])
p run([1, 2, 3], prs[1])
p run([1, 2, 3], prs[2])

pr = proc { upcase }
p "x".instance_eval(&pr)
p "y".instance_exec(&pr)
begin
  pr.call
rescue NameError => e
  p e.class, e.message
end
pa = proc { center(5) }
p "x".instance_eval(&pa)
begin
  pa.call
rescue NoMethodError => e
  p e.class, e.message
end

def length = 99
pl = proc { length }
p pl.call
p "abcd".instance_eval(&pl)
p run([1, 2], pl)

# a top-level def of a builtin's name: the builtin's on a String or an Array,
# the def's on an object of the program that has no method of the name
class Bar
  def nm = "bar"
end
p run(Bar.new, pl)
p run(Bar.new, proc { nm + length.to_s })

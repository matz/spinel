# Class's own method_missing answers a class only once its def has run.
class A; end
def pick(i) = [A, 5][i]
def ask(i)
  p pick(i).zork(i)
rescue NoMethodError => e
  puts e.message
end
ask(0)
ask(1)
class Class
  def method_missing(n, *a) = [:klass, name, n, a]
end
ask(0)
ask(1)

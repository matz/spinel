class Proxy
  def method_missing(name, *args, &b)
    "mm:#{name}:#{args.inspect}"
  end
end
pr = Proxy.new
v = (pr.foo = 5)
p v
p(pr.bar = 6)
w = (pr[1] = 7)
p w
def m(x) = (x.k = 9)
p m(pr)

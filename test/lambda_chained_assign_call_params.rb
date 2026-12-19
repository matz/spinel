pr = x = lambda { |s| s + "!" }
p pr.call("a")
pr2 = (y = lambda { |s| s + "?" })
p ["a", "b"].map(&pr2)
def m
  q = z = lambda { |s| s + "#" }
  q.call("c")
end
p m
pr3 = lambda { |s| s + "!" }.tap { }
p pr3.call("d")

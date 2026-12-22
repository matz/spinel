def option(n)
  [:turkic, :fold][n]
end

s = [+"iı", 1][0]
p s.upcase!(option(0)), s
s = [+"ßA", 1][0]
args = [option(1)]
p s.downcase!(*args), s

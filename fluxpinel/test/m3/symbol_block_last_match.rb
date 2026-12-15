# A Symbol block (&:sym, Symbol#to_proc) that matches leaves $~ in the
# method that calls it

def y2
  "mm" =~ /(m)/
  r = yield "abc", /(b)/
  [r, $1]
end
"t5" =~ /(\d)/
p y2(&:=~)
p $1
def y3(pr)
  "kk" =~ /(k)/
  r = pr.call("xyz", /(y)/)
  [r, $1]
end
p y3(:match?.to_proc), $1
p y3(:index.to_proc), $1
def y4
  "nn" =~ /(n)/
  r = [["abc", /(c)/]].map { |a, b| a.index(b) }
  [r, $1]
end
p y4, $1

m = /(a)(b)?(c)/.match("ac")
p $~
p m
def f(*a); a; end
p f(*$~)
def y2; yield(*$~); end
p y2 { |a, b| [a, b] }

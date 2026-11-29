# `&s` where s is a Symbol made at run time and, on a path that does not
# run, another kind: the Symbol is sent to each element.
s = "upcase".to_sym
s = 7 if ARGV.size > 99
p ["a"].map(&s)

t = "upcase".to_sym
t = 7 if ARGV.size > 99
p ["a", "b"].each(&t)

u = proc { |x| x * 2 }
u = "upcase".to_sym if ARGV.size > 99
p ["a"].map(&u)

v = "upcase".to_sym
v = proc { |x| x * 2 } if ARGV.size > 99
p ["a"].map(&v)

def reads_after_yield
  yield
  $1
end
"outer" =~ /(out)/
p reads_after_yield { "inner" =~ /(inn)/ }
p $1

def matches_then_yields
  "zz" =~ /(z)/
  yield
end
matches_then_yields { p $1 }

def both
  "q" =~ /(q)/
  yield
  $1
end
p both { "w" =~ /(w)/ }
p $1

def value_yield
  "k" =~ /(k)/
  v = yield
  [v, $1]
end
"t" =~ /(t)/
p value_yield { $1 }
p(value_yield { "u" =~ /(u)/; $1 })
p $1

def cond_yield
  "c" =~ /(c)/
  if yield
    $1
  end
end
"d" =~ /(d)/
p cond_yield { $1 == "d" }

def breaks
  "k" =~ /(k)/
  yield
  :not_here
end
"t" =~ /(t)/
p(breaks { "b" =~ /(b)/; break $1 })
p $1

begin
  matches_then_yields { "e" =~ /(e)/; raise "x" }
rescue
end
p $1

def run(x)
  "r" =~ /(r)/
  yield x
end
def run2(x)
  "s" =~ /(s)/
  run(x) { |u| [yield(u), $1] }
end
"v" =~ /(v)/
p run2(1) { |w| [w, $1] }

def each_yield
  "m" =~ /(m)/
  [1, 2].each { |i| yield i }
  $1
end
"n" =~ /(n)/
p each_yield { |i| p [i, $1] }

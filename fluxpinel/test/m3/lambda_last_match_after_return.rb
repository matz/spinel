# $~ in a lambda is the frame where it was written, also after that
# method has returned: a call leaves the caller's $~ alone

def make
  "zz" =~ /(z)/
  -> { "abc" =~ /(b)/; $1 }
end

def own_call(l)
  "qq" =~ /(q)/
  l.call
  $1
end

l = make
"x1" =~ /(\d)/
p l.call
p $1
p own_call(l)
p $1
5.times { l.call }
"y7" =~ /(\d)/
p $1, l.call, $1
pr = make
p [1, 2].map { |i| pr.call + i.to_s }
p $1

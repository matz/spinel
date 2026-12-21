# the values a yield passes are run in the yielding method's $~ frame, whatever the block does with $~
def one(s)
  yield s.match(/(\d)/)
  $1
end
p one("a1") { |m| $~ = m }
p one("b2") { |m| [m[0], $1] }

def last
  "b" =~ /b/
  yield "c".match(/c/)
  p $~[0]
end
last { |m| $~ = m }
last { |m| p $~, m[0] }

# the block reads its own frame's match, the values the method's
def reads
  "xy" =~ /y/
  yield $~[0], $&
  p $~[0]
end
def caller_reads
  "q7" =~ /\d/
  reads { |a, b| p a, b, $~[0] }
  p $~[0]
end
caller_reads

def many(s)
  yield s.match(/a/), s =~ /b/, $~[0]
  $~[0]
end
p many("ab") { |m, i, w| $~ = m; [i, w] }

def splat(s)
  yield(*s.match(/(c)(d)/).captures, $~[0])
  $~[0]
end
p splat("cd") { |*a| $~ = nil; p a }

def keyword(s)
  yield k: s.match(/e/)[0], j: $~[0]
  $~[0]
end
p keyword("e") { |k:, j:| $~ = nil; p [k, j] }

def inner
  "f" =~ /f/
  yield yield("g".match(/g/))
  p $~[0]
end
inner { |m| $~ = m; p m && m[0]; m }

def passed
  [yield("h".match(/h/)), $~[0]]
end
def nxt
  "i" =~ /i/
  p passed { |m| $~ = m; next 2 if m; 1 }
  p $~[0]
end
nxt

def call(&blk)
  "j" =~ /j/
  blk.call("k".match(/k/))
  p $~[0]
end
call { |m| $~ = m; 1 }

def defaulted
  "l" =~ /l/
  yield "m".match(/m/)
  p $~[0]
end
def of_default
  "n" =~ /n/
  defaulted { |m, d = $~[0]| p d; $~ = m }
  p $~[0]
end
of_default

def forwarding
  "o" =~ /o/
  yield "r".match(/r/)
  p $~[0]
end
def of_forwarding
  "s" =~ /s/
  forwarding { |m, &b| $~ = m; p b }
  p $~[0]
end
of_forwarding

def next_yield
  "t" =~ /t/
  p [1].map { next yield("u".match(/u/)) }
  p $~[0]
end
next_yield { |m| $~ = m; m[0] }

# a proc a parameter's default makes is the block's: its $~ is the caller's
def defaulting
  "y" =~ /y/
  yield
  p $~ && $~[0]
end
def of_proc_default
  "c" =~ /c/
  defaulting { |pr = proc { |m| $~ = m; 1 }| pr.call("z".match(/z/)); p $~ && $~[0] }
  p $~ && $~[0]
end
of_proc_default

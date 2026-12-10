# ~re matches $_, the line the method's gets read last, where the Regexp is
# held in a variable or a constant too
re = /b/
p(~re)
gets
p(~re, $~ && $~[0])
gets
p(~re, $~)

RX = /(\d)/
def digit
  gets
  p(~RX, $1)
end
digit

def piped(rx)
  r, w = IO.pipe
  w.puts "xyz"
  w.close
  r.gets
  ~rx
end
p piped(/z/)

# an Integer's ~ is no match
n = 5
p(~n, ~-1)

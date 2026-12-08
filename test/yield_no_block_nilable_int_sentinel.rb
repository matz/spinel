# A yield that may answer nil (an Integer or nil) inlined at a call with no
# block: the raise's placeholder value is the nilable Integer the yield's
# readers take.
def t
  p yield
rescue ArgumentError => e
  puts e.message
end

def maybe(i) = i.odd? ? nil : i

def ra
  t() if ARGV.size > 99
  maybe("x") if ARGV.size > 99
  [1, 2]
end

t { ra&.first(1, 2) }
t { maybe(3) }
t { maybe(4) }
begin
  t
rescue LocalJumpError => e
  puts e.message
end

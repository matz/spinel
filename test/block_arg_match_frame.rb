# A method that passes its block on, called by another that does too: its
# match stays its own, and the caller's $~ is as the caller left it.
def one(x, &b)
  return 7 unless x.is_a?(String)
  x.scan(/./, &b)
end
def two(x, &b) = one(x, &b)
def three(x, &b)
  r = two(x, &b)
  p [:three, r]
  r
end
def own(x, &b)
  return 7 unless x.is_a?(String)
  x =~ /(b)/
  yield x
  p [:own, $~[0], $1]
end
def pass(x, &b) = own(x, &b)

def go(x)
  "zz" =~ /(z)/
  one(x) { |z| z }
  p [$~[0], $1]
  two(x) { |z| z }
  p [$~[0], $1]
  three(x) { |z| z }
  p [$~[0], $1]
  pass(x) { |z| z }
  [$~[0], $1]
end
p go("ab"), go(1)

# grep's match stays out of a caller that hands its own block on, and is the
# caller's where grep is called with a proc
def pick(x, &b) = x.grep(/a(.)/, &b)
def picked
  "zz" =~ /(z)/
  r = pick(%w[ab ac]) { |v| v.upcase }
  [r, $~[0], $1]
end
p picked
[proc { |v| v * 2 }, nil].each do |q|
  r = %w[ab].grep(/a(.)/, &q)
  p [r, $1]
end

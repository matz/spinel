# A slot of nil, a small Integer and a Bignum is typed the Bignum, whose NULL is nil: read as nil, not as 0.
def pick(n)
  return nil if n == 0
  return 7 if n == 1
  2**70
end

def try(name)
  r = yield
  puts "#{name}: #{r.inspect}"
rescue StandardError => e
  puts "#{name}: #{e.class}"
end

def note(v)
  puts "arg #{v}"
  v
end

[0, 1, 2].each do |n|
  puts "-- #{n}"
  # An operator assignment runs its operand, then tests the receiver, then the operand.
  try("+=") { y = pick(n); y += note(1); y }
  try("-=") { y = pick(n); y -= 1; y }
  try("**=") { y = pick(n); y **= 2; y }
  try("<<=") { y = pick(n); y <<= 2; y }
  try(">>=") { y = pick(n); y >>= 2; y }
  # Both nil: the receiver's error.
  try("**= nil") { y = pick(n); e = n == 2 ? 3 : nil; y **= e; y }
  try("<<= nil") { y = pick(n); e = n == 2 ? 3 : nil; y <<= e; y }
  try("a += y") { y = pick(n); a = 2**80; a += y; a }
  try("a &= y") { y = pick(n); a = 2**80; a &= y; a }
  try("f += y") { y = pick(n); a = 1.5; a += y; a }
  # A builtin's argument.
  try("fetch") { y = pick(n); [1, 2, 3].fetch(y ? 1 : y) }
  try("[]") { y = pick(n); "abcdef"[y ? 1 : y] }
  try("take") { y = pick(n); [1, 2, 3].take(y ? 2 : y) }
  try("Array.new") { y = pick(n); Array.new(y ? 2 : y, 0) }
  try("*") { y = pick(n); "ab" * (y ? 2 : y) }
  try("round") { y = pick(n); 3.75.round(y ? 1 : y) }
  try("sqrt") { y = pick(n); Math.sqrt(y) }
  try("isqrt") { y = pick(n); Integer.sqrt(y) }
  try("Float") { y = pick(n); Float(y) }
  try("Rational") { y = pick(n); Rational(y) }
  try("5[]") { y = pick(n); 5[y] }
  try("coerce") { y = pick(n); 5.coerce(y) }
  try("pow") { y = pick(n); 10.pow(3, y) }
  try("divmod") { y = pick(n); 10.divmod(y) }
  # nil answers these.
  try("<=> nil") { y = pick(n); y <=> nil }
  try("to_f") { y = pick(n); y.to_f }
  try("to_i") { y = pick(n); y.to_i }
end

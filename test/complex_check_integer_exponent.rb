# A real ** an Integer is real, pow(b, m) is modular, and Integer#fdiv's
# Complex arm runs only once a Complex exists: a program with only these
# makes no Complex, so a boxed Math.sqrt and fdiv answer Floats.
def digits_mod(digits)
  10**digits
end

def backoff(attempts)
  [2**attempts, attempts**4 + 2]
end

def inverse(n)
  n**-n
end

def modpow(b, e, m)
  b.pow(e, m)
end

[16, 2.25, Marshal.load(Marshal.dump(9)), nil, "x"].each do |v|
  next unless v.is_a?(Numeric)
  puts Math.sqrt(v)
  puts v.fdiv(4)
end

p digits_mod(6)
p backoff(3)
p inverse(2)
p modpow(4, 13, 497)
p modpow(3, 200, 1_000_007)
p 7.pow(3)
p 3.fdiv(8)
p (-2.0)**backoff(1)[0]
p 2**100
x = 5
x **= 3
p x
f = -1.5
f **= 2
p f

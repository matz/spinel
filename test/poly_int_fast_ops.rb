# A boxed operand pair takes +, -, *, <, <=, > and >= through sp_poly_add and
# its siblings. Two Integers return from an inline head; another pair (a
# Bignum, a Float, nil) takes the full function.
vals = [7, -3, 0, 2**64, -(2**64), 2.5, -0.5, nil]

def show(v)
  v.is_a?(Float) ? v.round(6) : v
end

ops = [
  ->(x, y) { x + y }, ->(x, y) { x - y }, ->(x, y) { x * y },
  ->(x, y) { x < y }, ->(x, y) { x <= y }, ->(x, y) { x > y },
  ->(x, y) { x >= y }, ->(x, y) { x == y },
]
vals.each do |a|
  vals.each do |b|
    r = ops.map do |op|
      begin
        show(op.call(a, b))
      rescue => e
        e.class
      end
    end
    puts "#{a.inspect} #{b.inspect} #{r.inspect}"
  end
end

# The operators written out, on boxed locals
a = vals[0]
b = vals[1]
p a + b, a - b, a * b
p a < b, a <= b, a > b, a >= b, a == b
p b < a, b <= a, b > a, b >= a, a == a

big = vals[3]
f = vals[5]
p a + big, big - a, a * big
p a < big, big <= a, f > a, a >= f

# A loop over boxed counters
i = vals[2]
n = vals[0]
s = vals[2]
while i < n
  s += i * 3 - 1
  i += 1
end
p s
p i <= n, i >= n, i > n

# nil as the receiver raises NoMethodError
z = vals[7]
p((z < a rescue $!.class))
p((z + a rescue $!.class))

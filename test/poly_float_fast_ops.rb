# A boxed operand pair that holds a Float takes +, -, *, <, <=, > and >= from
# an inline head: two Floats, and for + - * an Integer beside a Float.
vals = [3, -2, 0, 2**53 + 1, 2.5, -0.0, 0.0, 2.0**53, Float::INFINITY, -Float::INFINITY, Float::NAN, nil]

ops = [
  ->(x, y) { x + y }, ->(x, y) { x - y }, ->(x, y) { x * y },
  ->(x, y) { x < y }, ->(x, y) { x <= y }, ->(x, y) { x > y },
  ->(x, y) { x >= y },
]
vals.each do |a|
  vals.each do |b|
    next unless a.is_a?(Float) || b.is_a?(Float)
    r = ops.map do |op|
      begin
        op.call(a, b)
      rescue => e
        e.class
      end
    end
    puts "#{a.inspect} #{b.inspect} #{r.inspect}"
  end
end

# A loop over an Array that mixes the two
mix = []
20.times { |i| mix << (i % 2 == 0 ? i : i * 0.5) }
s = 0.0
t = 0
m = mix[0]
mix.each do |v|
  s += v * 2.0 + 1.0
  t = v - t
  m = v if v > m
end
p s, t, m, mix.map { |v| v * 2 }.first(4), mix.sum, mix.min

# An Integer counter that turns into a Float on the way
c = mix[2]
c += 0.5
c -= 1
c *= 3
p c, c.class

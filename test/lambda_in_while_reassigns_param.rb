# A lambda made in a while body whose body multiplies its own parameter:
# the parameter is the lambda's, not a value the loop grows.
i = 0
while i < 1
  i += 1
  f = ->(b) { b = b * 2; b }
  g = ->(a, b) { b *= 3; [a, b] }
end
p f.call(2)
p g.call(1, 2)
x = 1
i = 0
while i < 70
  i += 1
  x = x * 2
  h = ->(n) { n = n * n; n }
end
p x
p h.(7)

# The inner fold only sees the outer accumulator as an operator
# destination. Its slot still changes when the outer fold widens.
[2, 3].each_with_index.inject(0) do |a, pair|
  [2, 3].each_with_index.inject(0) do |b, q|
    p (a += 1).to_f
    0
  end
  0.5
end

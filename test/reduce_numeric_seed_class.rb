# The first call sees the seed itself. The inner fold captures the
# outer accumulator before and after the first Float answer.
[2, 3].each_with_index.inject(0) do |a, pair|
  [2, 3].each_with_index.inject(0) { |b, q| p a + 1; 0.5 }
  0.5
end

# The accumulator's type also reaches method arguments and local copies.
def half(n) = n / 2
p [1, 2].each.with_index(1).reduce(3) { |sum, (v, i)| p half(sum); 1.5 }
p [1, 2].reduce(0) { |total, x| copy = total; p copy.class; total + 0.5 }
p [1, 2].inject(0.5) { |memo, n| p memo.class; n }

# With no calls the seed survives, including an implicit first element.
p [1, 2].take(0).reduce(0) { |a, x| 0.5 }
p [1].inject { |a, x| 0.5 }

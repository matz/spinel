# A finite lazy chain with with_index after a stage, or forced by eager,
# answers as CRuby's.
nums = [3, -1, 4, -1, 5]
p nums.lazy.map(&:abs).with_index.to_a
p nums.lazy.map { |x| x * 2 }.with_index.first(2)
p nums.lazy.select(&:positive?).with_index(1).map { |x, i| x * i }.to_a
p nums.lazy.with_index.to_a
p nums.lazy.map(&:abs).eager.sort
p nums.lazy.select(&:positive?).eager.map { |x| x * 2 }
p nums.lazy.reject(&:negative?).eager.sum
p nums.lazy.eager.count

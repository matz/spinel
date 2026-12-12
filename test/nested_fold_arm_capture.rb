# The inner fold reads the widened outer slot. It must see 0.5 on
# the second turn even though both accumulators have Integer seeds.
[2, 3].each_with_index.inject(0) do |a, pair|
  [2, 3].each_with_index.inject(0) do |b, q|
    p (a + 1).to_f
    0.5
  end
  0.5
end

# A with_index { } after each_slice on a literal runs only as far as the chain is forced.
p (1..4).lazy.each_slice(2).with_index { |s, i| p [s, i] }.first(1)

# product, combination, permutation, repeated_combination,
# repeated_permutation and each_index are Array's alone. On a Hash, a String
# or a Range held in a mixed Array (a boxed receiver) they raise
# NoMethodError, as in CRuby, where the boxed call answered over the Hash's
# pairs or the Range's members; an Array still answers.
vals = [{a: 1}, "st", (1..2), [9, 8]]
vals.each do |v|
  r = []
  r << (v.product([1]) rescue $!.class)
  r << (v.product rescue $!.class)
  r << (v.product([1], [2]) rescue $!.class)
  r << (v.product([1]) { |x| } rescue $!.class)
  r << (v.combination(1).to_a rescue $!.class)
  r << (v.combination(1) { |x| } rescue $!.class)
  r << (v.permutation.to_a rescue $!.class)
  r << (v.permutation(1) { |x| } rescue $!.class)
  r << (v.repeated_combination(1).to_a rescue $!.class)
  r << (v.repeated_combination(1) { |x| } rescue $!.class)
  r << (v.repeated_permutation(1).to_a rescue $!.class)
  r << (v.repeated_permutation(1) { |x| } rescue $!.class)
  r << (v.each_index.to_a rescue $!.class)
  r << (v.each_index { |i| } rescue $!.class)
  p r
end

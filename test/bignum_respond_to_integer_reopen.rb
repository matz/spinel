class Integer
  def own = self + 5

  private
  def helper(n) = self + n
end

p (2**70).respond_to?(:own), (2**70).respond_to?(:helper), (2**70).respond_to?(:helper, true)
[2**70, -(2**70), 3, "s"].each do |x|
  p x.respond_to?(:own), x.respond_to?("helper"), x.respond_to?(:helper, true)
  p x.respond_to?(:absent), x.respond_to?(:pow)
end

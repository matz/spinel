# A singleton_method_added hook sees each def a string class_eval makes in
# a `class << self` body. Not grafted.
module F
  def self.singleton_method_added(n) = puts("sma #{n}")
  class << self
    %w[a b].each do |m|
      class_eval "def #{m} = :#{m}"
    end
  end
end
p F.a, F.b

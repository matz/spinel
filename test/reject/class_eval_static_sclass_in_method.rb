# A `class << self` in a method's body opens the singleton class when the
# method runs: the defs of a string class_eval there are not grafted.
class K
  def self.setup
    class << self
      %w[a b].each do |m|
        class_eval "def #{m} = :#{m}"
      end
    end
  end
end
p K.respond_to?(:a)
K.setup
p K.a

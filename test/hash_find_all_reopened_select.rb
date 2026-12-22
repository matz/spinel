class Array
  def select
    [:mine]
  end
end

pairs = {a: 1, b: 2}
p pairs.find_all { |key, value| value.even? }
p pairs.find_all { |pair| pair.first == :a }
p [1, 2].select { true }

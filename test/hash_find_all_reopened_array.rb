class Array
  def find_all
    [:mine]
  end
end

pairs = {a: 1, b: 2}
p pairs.find_all { |key, value| value == 2 }
p [1, 2].find_all { true }

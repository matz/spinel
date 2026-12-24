class Hash
  def select(&b) = [:my_select, super(&b)]
end
p({a: 1, b: 2}.select { |k, v| v > 1 })

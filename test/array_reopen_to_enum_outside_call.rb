class Array
  def double_each = each { |x| yield x * 2 }
end
p [1,2].to_enum(:double_each).to_a

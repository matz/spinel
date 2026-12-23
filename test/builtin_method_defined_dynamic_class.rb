k = [Integer, String]
p k.map { |c| c.method_defined?(:upcase) }
c = k.last
p c.method_defined?(:upcase)

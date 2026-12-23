class Outer
  def [](v) = v
end
r = [1].empty? ? {} : Outer.new
up = [1].empty?
p ["Ab"].map(&(!up ? r[:upcase].tap { } : r[:downcase]))
p ["Ab"].map(&(up ? r[:upcase].tap { } : r[:downcase]))
p ["Ab"].map(&r[:swapcase].tap { |s| s }.itself)

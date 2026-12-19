class Outer
  def [](v) = v
end
r = [1].empty? ? {} : Outer.new
up = [1].empty?
p ["Ab"].map(&(up ? r[:upcase] : r[:downcase]))
p ["Ab"].map(&(!up ? r[:upcase] : r[:downcase]))

class String
  def mychars = ["Q"]
  alias_method :chars, :mychars
end
"ab".each_char.with_index { |c, i| p [c, i] }
p "ab".each_line.map { |l| l }

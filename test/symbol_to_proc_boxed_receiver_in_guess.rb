class Outer
  def [](v) = v
end
r = ARGV.empty? ? Outer.new : {}
p ["ab"].map(&r[:upcase])

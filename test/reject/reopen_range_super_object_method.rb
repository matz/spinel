# spinel: reject-unsupported: super in a reopened Range method to_s, which reaches Object's or Kernel's method of the name, is not supported
class Range
  def to_s = ($never ? super : "R")
end
puts (1..2).to_s

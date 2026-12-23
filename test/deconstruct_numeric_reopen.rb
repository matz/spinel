# an array pattern calls a deconstruct reopened on Numeric, whose self is boxed
class Numeric
  def deconstruct(d = 1) = [d, 2]
end
class VNumeric < Numeric; end
case VNumeric.new
in [a, b] then p [a, b]
end
[VNumeric.new, "s"].each { |o| case o; in [a, b] then p [a, b]; else p :no; end }

# The second turn sees a Float despite the Integer seed. Method#===
# receives the subject in the representation of the current block arm.
class Pattern
  def self.above_quarter(n) = n > 0.25
end

matches = Pattern.method(:above_quarter)
[2, 4].each_with_index.inject(0) do |a, _pair|
  p(case a when matches then :yes else :no end)
  0.5
end

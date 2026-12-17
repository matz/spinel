class OwnCapture
  def self.instance_method(name) = :mine
  def color = :red
end
class DerivedCapture < OwnCapture
end
method = (ARGV.empty? ? OwnCapture : DerivedCapture).instance_method(:color)
p method

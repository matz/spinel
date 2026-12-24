class K3
  def self.method_missing(n, *a) = "mm:#{n}"
  def self.vis = "v"
  private_class_method :vis
end
puts K3.vis

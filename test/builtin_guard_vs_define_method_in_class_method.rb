class String
  def self.install; unless method_defined?(:late_m); define_method(:late_m) { "late" }; end; end
  install
  unless method_defined?(:late_m); def late_m; "own"; end; end
end
p "x".late_m

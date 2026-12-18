class Factory
  def self.build(...) = :built
  private_class_method :build
end
a = [1]
begin
  Factory.build(a[ARGV.size + 2], p(:next))
rescue NoMethodError => e
  p e.name
end

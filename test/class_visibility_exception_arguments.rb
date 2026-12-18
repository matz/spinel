class Factory
  def self.build(*) = :wrong
  private_class_method :build
end
begin
  Factory.build
rescue NoMethodError => e
  p e.name, e.receiver, e.args
end

H = Hash
class Class
  private
  def new(*) = :wrong
end
begin
  H.new(p(:arg), "abc".upcase, [1, 2])
rescue NoMethodError => e
  p e.name, e.receiver, e.args
end

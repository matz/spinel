H = Hash
E = Errno::EACCES
class Hash; end
class Class
  private
  def new(*) = self
end
begin
  p H.new(p(:arg))
rescue NoMethodError => e
  puts e.message
end
begin
  p E.new
rescue NoMethodError => e
  puts e.message
end
class Hash
  private_class_method :new
  public_class_method :new
end
p H.new

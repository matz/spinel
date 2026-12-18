H = Hash
class Hash
  def self.method_missing(name, *args)
    p name, args
    :handled
  end
end
class Class
  private
  def new(*) = :wrong
end
p H.new(p(:arg))
p H.send(:new)
class Hash
  public_class_method :new
end
p H.new

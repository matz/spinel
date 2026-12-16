# The nearest visibility wins, even when the class only changes
# visibility and inherits the body. NameError reports the lookup class.
class Object
  protected
  def hidden_mark = :root
end
class Plain
  def self.hidden_mark = :own
  private_class_method :hidden_mark
end
class Other; end
class String
  public :hidden_mark
end

[Plain, Other, String, "hi", 42].each do |v|
  begin
    p v.public_method(:hidden_mark).call
  rescue NameError => e
    p e.message, e.name, e.receiver
  end
end

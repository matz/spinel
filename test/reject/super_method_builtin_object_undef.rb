# A reopened Object's concat, undefined, does not stop the lookup: String
# answers concat ahead of Object, so super_method is String#concat in CRuby.
# spinel: reject-unsupported: Method#super_method is not supported where the method behind is a builtin's (String#concat)
class Object
  def concat(v) = "obj"
  undef_method :concat
end
class SafeBuffer < String
  def concat(value) = super(value.upcase)
end
p SafeBuffer.new("a").method(:concat).super_method

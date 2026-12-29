# A String subclass written as `class Other < ::String`: self.class in the
# program's String methods is the subclass for its instances.
class Other < ::String; end
class String
  def kind = [self.class, instance_of?(String)]
end
p Other.new("b").kind, "c".kind

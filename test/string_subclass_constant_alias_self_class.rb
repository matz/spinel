# A String subclass whose superclass is written through a constant
# (`S = String`, then `class MyS < S`): self.class in the program's String
# methods is the subclass for its instances.
S = String
T = S
class MyS < T; end
class Other < ::String; end
class String
  def kind = [self.class, instance_of?(String)]
end
p MyS.new("a").kind, Other.new("b").kind, "c".kind

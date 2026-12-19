S = Struct.new(:x)
class << S
  alias saved []
  def private_class_method(*names)
    p names
  end
end
class X
  S.private_class_method(:saved, def self.added; 1; end)
end
p X.respond_to?(:added), S.respond_to?(:added), S.respond_to?(:saved)
p X.added

Base = Struct.new(:x)
class << Base
  alias saved []
end
class Child < Base
  def self.run
    row = public_send(:saved, 1)
    p row.class, row.x
  rescue NoMethodError => e
    p e.name
  end
end
Child.run
Base.private_class_method(:saved)
Child.run

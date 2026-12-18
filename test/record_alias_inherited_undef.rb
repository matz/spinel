Base = Struct.new(:x)
class << Base
  alias saved []
  def wrap
    send(:saved, 3)
  end
end
class Child < Base; end
p Child.wrap.x
class << Base
  undef saved
end
begin
  p Child.wrap.x
rescue NoMethodError => e
  p e.name
end

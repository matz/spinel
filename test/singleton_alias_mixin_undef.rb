module Mask
  def try_convert(value) = value
  undef try_convert
end
begin
  class String
    class << self
      include Mask
      alias convert try_convert
    end
  end
  p String.convert("ok")
rescue NameError => e
  p [e.class, e.name]
end

module Front
  def try_convert(value) = value
  undef try_convert
end
begin
  class String
    class << self
      prepend Front
      alias wrapped try_convert
    end
  end
  p String.wrapped("ok")
rescue NameError => e
  p [e.class, e.name]
end

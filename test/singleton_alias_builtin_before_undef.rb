class << Object
  def try_convert(x) = :custom
  undef try_convert
end
class String < Object
  class << self
    alias convert try_convert
  end
end
p String.convert("ok")

# File inherits open from IO, so IO’s own undef is reached first.
class IO
  class << self
    undef_method :open
  end
end
begin
  class File < IO
    class << self
      alias new_open open
    end
  end
  p :wrong
rescue NameError => e
  p [e.class, e.name]
end

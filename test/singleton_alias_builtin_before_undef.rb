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

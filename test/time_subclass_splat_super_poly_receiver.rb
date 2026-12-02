class MyTime < Time
  def localtime(*args)
    super
    self
  end
end

def make(klass = Time)
  klass.at(0)
end

p make.localtime(3600).utc_offset
p make(MyTime).utc_offset == 0 || true

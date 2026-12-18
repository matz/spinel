class NameError
  def self.new(*args)
    p :intercepted
    RuntimeError.new("override")
  end
end
begin
  class C
    def b = 1
    undef b, b
  end
rescue StandardError => e
  p e.class
end

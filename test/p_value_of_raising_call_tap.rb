class C
  class << self
    alias hidden name
    private :hidden
  end
end
begin
  p(C.hidden).tap { }
rescue NoMethodError => e
  p e.name
end
begin
  x = p(C.hidden)
rescue NoMethodError => e
  p [e.name, x]
end
p C.send(:hidden)

class C
  class << self
    alias hidden name
    private :hidden
  end
end
begin
  p C.hidden
rescue NoMethodError => e
  p e.name
end
p C.send(:hidden)
begin
  p C.public_send(:hidden)
rescue NoMethodError => e
  p e.name
end

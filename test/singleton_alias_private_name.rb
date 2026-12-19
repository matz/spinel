class A
  class << self
    alias saved_name name
    private :saved_name
  end
end
begin
  p A.saved_name
rescue NoMethodError => e
  p e.name
end
p A.send(:saved_name)
begin
  p A.public_send(:saved_name)
rescue NoMethodError => e
  p e.name
end

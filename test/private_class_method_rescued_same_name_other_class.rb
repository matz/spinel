class C
  def self.a; 1; end
end
class D
  def self.a; 1; end
  def self.b; 2; end
  begin
    private_class_method :b, :zz, :a
  rescue NameError
  end
end
p((D.a rescue "priv"), (D.b rescue "priv"))
puts C.a

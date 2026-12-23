class Z; def b; 1; end; end
class C
  def a; 1; end
  def b; 2; end
  begin
    private :a, :zz, :b
  rescue NameError
  end
end
puts C.new.b
puts Z.new.b

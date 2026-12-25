class C
  def a; 1; end
  def b; 2; end
  if true
    def c; 3; end
  end
  begin
    private :a, :c, :b
  rescue NameError
  end
end
p C.new.respond_to?(:a), C.new.respond_to?(:b), C.new.respond_to?(:c)

class A2
  begin
    raise "x"
  rescue
    def r = 1
  else
    def o = 3
  end
end
p A2.instance_methods(false).sort
p A2.new.respond_to?(:o)

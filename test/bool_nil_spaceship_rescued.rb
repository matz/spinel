# a def the body leaves before is not Object's
begin
  raise "x"
  class Object
    def <=>(o) = 7
  end
rescue RuntimeError
  p :rescued
end
p true <=> true
p nil <=> nil
p true <=> false

x = "old"
begin
  x = (+"new").tap { |t| t << "!"; raise "boom" }
rescue
end
p x

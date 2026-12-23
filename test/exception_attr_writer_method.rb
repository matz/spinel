# A Method of a visibility word may name an exception's attribute writer
class Hidden < StandardError
  attr_accessor :code
  begin
    method(:private).call(:code=)
  rescue NoMethodError
  end
end
begin
  raise Hidden
rescue Hidden, IOError => e
  begin
    e.code = 1
  rescue NoMethodError => n
    puts n.class
  end
  p e.instance_variable_get(:@code)
end

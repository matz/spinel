# A send of a word and of a name only the run knows may close an exception's attribute writer
class Hidden < StandardError
  attr_accessor :code
  def self.hide(word, name)
    send(word, name)
  rescue NoMethodError
  end
end
def text(s) = (s + "").to_sym
Hidden.hide(text("private"), text("code="))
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

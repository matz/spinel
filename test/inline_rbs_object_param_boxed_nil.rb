# A boxed value (a method typed `untyped`) that is nil, handed to a
# parameter a signature types as a class, raises CRuby's NoMethodError at
# the first call on the parameter.
class Hat
  #: (String) -> void
  def initialize(s)
    @s = s
  end

  #: () -> String
  def name
    @s
  end
end

#: (Hat) -> String
def show(hat)
  hat.name
end

#: (Integer) -> untyped
def find(id)
  id == 1 ? Hat.new("abc") : nil
end

[1, 3].each do |id|
  begin
    puts show(find(id))
  rescue NoMethodError => e
    puts "NoMethodError #{e.name}"
  end
end

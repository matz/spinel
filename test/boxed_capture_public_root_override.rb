# A visibility word can close a public inherited method without
# defining a new body. A nearer declaration can reopen it.
class Object
  def hidden_mark = :root
end
class Numeric
  private :hidden_mark
end
class Float
  public :hidden_mark
end
class TrueClass
  private :hidden_mark
end
class NilClass
  protected :hidden_mark
end
class Closed
  protected :hidden_mark
end
class Child < Closed; end

[1, 2.0, "x", true, false, nil, Child.new, Closed].each do |o|
  begin
    p o.public_method(:hidden_mark).name
  rescue NameError => e
    puts e.message
    p e.name, e.receiver
  end
end

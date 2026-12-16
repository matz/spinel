# Changing visibility needs no new body. Check both the lookup class
# and the selected visibility when the capture fails.
class Object
  private def hidden_mark = :root
end
class Numeric
  public :hidden_mark
end
class Float
  protected :hidden_mark
end
class Pub
  public :hidden_mark
end
class Child < Pub; end
class Closed < Pub
  protected :hidden_mark
end
class Other; end

[1, 2.0, "s", Pub.new, Child.new, Closed.new, Other.new].each do |v|
  begin
    p v.public_method(:hidden_mark).call
  rescue NameError => e
    puts e.message
    p e.name, e.receiver
  end
end

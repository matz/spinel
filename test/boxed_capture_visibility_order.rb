# The declaration changes lookup from this point forward. A class with
# no explicit superclass can publish the inherited method without a def.
class Object
  private def hidden_mark = :hidden
end
class Pub; end

[1, Pub.new].each do |v|
  begin
    p v.public_method(:hidden_mark).call
  rescue NameError => e
    puts e.message
  end
end

class Numeric; public :hidden_mark; end
class Pub; public :hidden_mark; end
class Closed < Pub; protected :hidden_mark; end

[1, Pub.new].each { |v| p v.public_method(:hidden_mark).call }
[Pub.new, Closed.new].each do |v|
  p v.respond_to?(:hidden_mark), v.respond_to?(:hidden_mark, true)
end

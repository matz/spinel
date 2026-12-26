# respond_to? with a name the run gives, and through a Method of it, of an
# Object private method a class makes public (or protected) with no def of
# its own: the class's word, as a literal respond_to? answers.
class Object
  private def hidden_mark = :hidden
end
class Pub; end
class Pub; public :hidden_mark; end
class Closed < Pub; protected :hidden_mark; end
class Plain; end
[Pub.new, Closed.new, Plain.new].each do |v|
  p v.method(:respond_to?).call(:hidden_mark)
  h = [:hidden_mark, :x][ARGV.size]
  p v.respond_to?(h), v.respond_to?(h, true), v.respond_to?(:hidden_mark)
end
p Pub.new.hidden_mark

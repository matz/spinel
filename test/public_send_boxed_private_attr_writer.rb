# A private attr_writer on a boxed receiver raises NoMethodError while
# another class of the value has a public writer: public_send of the
# writer's name, an assignment and a multiple assignment, each a statement.
# An Array or Hash subclass instance, boxed as its Array or Hash, raises the
# same, and so does the value form.
class Conn
  attr_reader :request
  private
  attr_writer :request
end
class Other
  def request=(v)
    @v = v
  end
end
class Open
  attr_accessor :request
end
class List < Array
  private
  attr_writer :request
end
class Table < Hash
  private
  attr_writer :request
end

def try_set(label, o)
  yield
  puts "#{label} #{o.class} set"
rescue NoMethodError => e
  puts "#{label} #{o.class} #{e.class}: #{e.message}"
end

[Conn.new, Other.new, Open.new, List.new, Table.new].each do |o|
  try_set("public_send", o) { o.public_send(:request=, 7) }
  try_set("assign", o) { o.request = (puts "argument"; 8) }
  try_set("masgn", o) { o.request, _ = (puts "value"; 9) }
  try_set("value", o) { x = o.public_send(:request=, 10); puts x }
end

# a nil value's side effects run before the raise
[Conn.new, Other.new].each do |o|
  try_set("assign nil", o) { o.request = (puts "nil argument"; nil) }
  try_set("masgn nil", o) { o.request, _ = (puts "nil value"; nil) }
end

# a public writer declared again below an undef_method of it is defined
class Base
  attr_accessor :request
  undef_method :request=
end
class Child < Base
  attr_writer :request
end
[Child.new, Other.new].each do |o|
  try_set("redeclared", o) { o.request = 5 }
  try_set("redeclared value", o) { x = (o.request = 6); puts x }
end

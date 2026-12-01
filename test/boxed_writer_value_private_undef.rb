# An assignment used as a value on a boxed receiver raises NoMethodError for
# a private attr_writer, as the statement does, after the value and its side
# effects run; a writer that undef_method removed raises "undefined method"
# in both forms.
class Conn
  attr_accessor :request
  private :request=
end
class Other
  attr_accessor :request
end
class List < Array
  attr_accessor :request
  private :request=
end
class Base
  attr_accessor :request
  undef_method :request=
end

$n = 0
def nilm
  $n += 1
  nil
end

def t(label)
  r = yield
  p [label, :ok, r]
rescue NoMethodError => e
  p [label, e.message]
end

objs = [Conn.new, Other.new, List.new, Base.new]
objs.each { |o| t("value #{o.class}") { x = (o.request = 3); x } }
objs.each { |o| t("value nil #{o.class}") { x = (o.request = (nilm; nil)); x } }
objs.each { |o| t("statement #{o.class}") { o.request = 5; o.request } }
p $n

def mk(i) = [Conn.new, Other.new][i]
t("value from a call") { x = (mk(0).request = (puts "value ran"; 4)); x }
t("value nil from a call") { x = (mk(0).request = (puts "nil value ran"; nil)); x }

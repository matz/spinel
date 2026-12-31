# Regression test for guard-class methods moved onto Object ("mo_guard"):
# bare calls (user class and top-level main), typed user-class and builtin calls,
# method_missing dispatch (including TY_EXCEPTION), instance_eval, Object#self
# calls, boxed TY_POLY calls, boxed Method#source_location, implicit
# conversions, and non-hash op hooks.
class Regexp
  def only_re_pub
    :re
  end
  def []=(k, v)
    [:re_aset, k, v]
  end
  def to_hash
    { a: 1 }
  end
  def to_int
    2
  end
end

class StandardError
  def method_missing(m, *a)
    [:se_mm, m, a]
  end
end

class Object
  def call_from_object
    only_re_pub
  end
end

class Plain
  def call_bare
    only_re_pub
  end
end

class PlainMM
  attr_reader :log
  def initialize
    @log = []
  end
  def method_missing(m, *a)
    @log << [m, a]
    [:plain_mm, m, a]
  end
  def call_bare
    only_re_pub
  end
end

# 1. Bare call in unrelated class without method_missing -> NameError (not NoMethodError)
begin
  Plain.new.call_bare
rescue NameError => e
  p [e.class, e.message]
end

# 2. Top-level bare call on main -> NameError (not NoMethodError)
begin
  only_re_pub
rescue NameError => e
  p [e.class, e.message]
end

# 3. Bare call in unrelated class with method_missing -> calls PlainMM#method_missing
p PlainMM.new.call_bare

# 4. Explicit call on unrelated class with method_missing -> calls PlainMM#method_missing
p PlainMM.new.only_re_pub

# 5. Explicit call on unrelated class without method_missing -> NoMethodError
begin
  Plain.new.only_re_pub
rescue NoMethodError => e
  p [e.class, e.message]
end

# 6. Non-object builtin with null builtin_class_of_type (TY_EXCEPTION) -> StandardError#method_missing
p StandardError.new("x").only_re_pub

# 7. Direct call on Regexp & instance_eval on Regexp vs Plain
p(/a/.only_re_pub)
p(/a/.instance_eval { only_re_pub })
begin
  Plain.new.instance_eval { only_re_pub }
rescue NameError => e
  p [e.class, e.message]
end

# 8. Bare call inside Object#call_from_object on Regexp -> runs Regexp#only_re_pub
p(/a/.call_from_object)

# 9. Boxed TY_POLY dispatch for Regexp vs PlainMM & Method#source_location
[ /b/, PlainMM.new ].each do |v|
  p v.only_re_pub
end
bx = ARGV.empty? ? /a/ : "hi"
p bx.method(:only_re_pub).source_location[1]

# 10. Implicit conversions from guard class still work and do not leak to Plain
p Hash(/x/)
begin
  p Hash(Plain.new)
rescue TypeError => e
  p [e.class, e.message]
end
p [10, 20, 30][/x/]
begin
  p [10, 20, 30][Plain.new]
rescue TypeError => e
  p [e.class, e.message]
end

# 11. Non-hash operator hook ([]=) moved onto Object from Regexp must not hide
#     PlainMM#method_missing on boxed []= dispatch (verify side-effect log!)
mm = PlainMM.new
y = ARGV.length == 0 ? mm : [1]
y[0] = 99
p mm.log

# 12. Method, UnboundMethod, and Class values do not inherit Regexp's mo_guard method
[1.method(:+), Integer.instance_method(:+), (ARGV.empty? ? String : Integer), Plain].each do |r|
  begin
    r.only_re_pub
  rescue NoMethodError => e
    p [:nm, e.class, e.name]
  end
end
m_meth = 1.method(:+)
begin
  m_meth.only_re_pub
rescue NoMethodError => e
  p [:typed_method, e.class, e.name]
end
m_umeth = Integer.instance_method(:+)
begin
  m_umeth.only_re_pub
rescue NoMethodError => e
  p [:typed_umethod, e.class, e.name]
end
cls_val = ARGV.empty? ? String : Integer
begin
  cls_val.only_re_pub
rescue NoMethodError => e
  p [:typed_cls, e.class, e.name]
end
begin
  Plain.only_re_pub
rescue NoMethodError => e
  p [:const_cls, e.class, e.name]
end

# 13. Builtin and Object.new instance_eval blocks raise NameError (not NoMethodError)
def make_int = 1
def make_re = /z/
p make_re.instance_eval { only_re_pub }
begin
  1.instance_eval { only_re_pub }
rescue NameError => e
  p [:ie_int, e.class, e.name]
end
begin
  "hi".instance_eval { only_re_pub }
rescue NameError => e
  p [:ie_str, e.class, e.name]
end
begin
  Object.new.instance_eval { only_re_pub }
rescue NameError => e
  p [:ie_obj, e.class, e.name]
end
o_plain = Object.new
begin
  o_plain.instance_eval { only_re_pub }
rescue NameError => e
  p [:ie_obj_loc, e.class, e.name]
end
begin
  make_int.instance_eval { only_re_pub }
rescue NameError => e
  p [:ie_make_int, e.class, e.name]
end

# 14. Polymorphic instance_eval with blank slates, BasicObject.new, Object.new, WithOwn, and Integer
class BlankSlate < BasicObject; end
class WithOwn
  def only_re_pub = :own
end
[/a/, WithOwn.new, BlankSlate.new, BasicObject.new, Object.new, 1].each do |v|
  begin
    p v.instance_eval { only_re_pub }
  rescue NameError => e
    p [:poly_ie, e.class, e.name]
  end
end

# instance_method and method of a name whose def has not run yet raise
# NameError, as CRuby's do; once the def has run they capture it.
class K; def a = 1; end
begin; K.instance_method(:d); rescue NameError => e; p e.class, e.message; end
begin; K.new.method(:d); rescue NameError => e; p e.class, e.message; end

class K
  begin; instance_method(:d); rescue NameError => e; p e.message; end
  def d = 4
  p instance_method(:d).name
end
p K.instance_method(:d).bind(K.new).call
p K.new.method(:d).call

class P; def a = 1; end
class Q < P; end
begin; Q.instance_method(:d); rescue NameError => e; p e.message; end
begin; Q.new.method(:d); rescue NameError => e; p e.message; end
class P; def d = 5; end
p Q.instance_method(:d).owner, Q.new.method(:d).call

class R
  begin; instance_method(:e); rescue NameError => e; p e.message; end
  define_method(:e) { 6 }
  p instance_method(:e).owner
end
p R.new.method(:e).call

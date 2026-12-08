# A define_method block with an implicit rescue reads a String parameter
# the call made (`"a" + "b"`). No one else holds it, so the class body's
# statements write it once, and every call of the method appends to that
# one object, as in CRuby.
class Foo
  def self.log(name, buf)
    define_method("#{name}_log") do
      buf << "!"
      buf
    rescue => e
      "rescued #{e.class}"
    end
  end

  log :a, "a" + "b"
end
f = Foo.new
p f.a_log, f.a_log, Foo.new.a_log

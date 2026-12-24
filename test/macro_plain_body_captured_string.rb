class Foo
  def self.log(name, buf)
    define_method("#{name}_log") do
      buf << "!"
      buf
    end
  end
  log :a, "a" + "b"
end
f = Foo.new
p f.a_log
p f.a_log

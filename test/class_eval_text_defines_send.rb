# A class_eval text may define send after another text of the class body has
# sent: each later send calls the program's own.
class A
  class_eval("send(:attr_reader, :x)")
  class_eval('def self.send(*args); puts "custom"; end; send(:attr_reader, :y)')
end
p A.new.respond_to?(:x), A.new.respond_to?(:y)
class B
  class_eval("public_send(:attr_reader, :z)")
  class_eval <<~RUBY
    def self.public_send(*args); puts "own public_send"; end
    public_send(:attr_reader, :w)
  RUBY
end
p B.new.respond_to?(:z), B.new.respond_to?(:w)

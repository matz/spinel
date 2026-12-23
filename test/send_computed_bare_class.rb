# A name read at run time sent to a class or module that has no class method
# of its own reaches the methods every class has.
class C; end
module M; end
name = [:name].sample

p C.send(name), M.send(name), C.__send__(name), M.public_send(name)
p C.method(name).call, M.method(name).call
p C.send(["to_s"].sample), M.send([:inspect].sample)
p C.send([:superclass].sample)
begin
  C.send([:no_such_name].sample)
rescue NoMethodError => e
  puts e.message
end

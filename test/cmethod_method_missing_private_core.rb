# A call with an explicit receiver of a method Kernel gives every object
# privately (printf, puts, format, sleep, exit) reaches the class's own
# method_missing, as CRuby's dispatch has it: a private method called on a
# receiver is missing to the caller. A public method of Module or Class
# (name, new, instance_methods) stays the builtin's, as before.
class K
  def self.method_missing(n, *a) = [:mm, n, a]
  def self.respond_to_missing?(n, p = false) = true
end
module M
  def self.method_missing(n, *a) = [:mod, n, a]
  def self.respond_to_missing?(n, p = false) = true
end
p K.printf("x%d", 1)
p K.puts(1, 2)
p K.format("%d", 2)
p K.sleep(0)
p K.exit(3)
p K.name
p K.new.class
p M.puts(:a)
p M.print
p M.name
p K.instance_methods(false)

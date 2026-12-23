# A rescue LoadError around a module_function is kept where the program
# defines a singleton_method_added: module_function makes a singleton
# method, whose hook may raise the LoadError the clause takes

module M
  def self.singleton_method_added(n) = (raise LoadError, "hook" if n == :h)
  def h = 1
  begin
    module_function :h
  rescue LoadError
    p :rescued
  end
end
p :done

# A declaration in a rescued body may run the program's own code, a method of the name or a hook: what follows it
# is not sure to run
module M
  def private(*) = raise("own")
end
class A
  extend M
  begin
    private
    def x = 1
  rescue RuntimeError => e
    p e.message
  end
end
p A.new.respond_to?(:x)

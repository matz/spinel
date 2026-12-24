def boom = raise("x")
begin
  class A1
    def m = :bad
    boom
    alias_method :n, :m
  end
rescue
end
p A1.instance_methods(false)
p((A1.new.n rescue $!.class))

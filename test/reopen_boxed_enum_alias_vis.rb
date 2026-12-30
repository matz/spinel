def call_sz_before(x)
  x.sz_before
end

def call_sz_kw_before(x)
  x.sz_kw_before
end

def call_sg_before(x)
  x.sg_alias_before
end

class Enumerator
  def my_m = 42
  private :my_m
  def self.my_m = 99
  alias_method :sz_before, :my_m
  alias sz_kw_before my_m
  alias_method :sg_alias_before, :my_m
  alias_method :sz_after, :my_m
  def pub_m = 7
  alias_method :sz_pub, :pub_m
end

e = [[1, 2].each, 2][ARGV.size]

begin
  p [:before_alias_method, call_sz_before(e)]
rescue NoMethodError
  p [:before_alias_method, :no_method]
end

begin
  p [:before_alias_kw, call_sz_kw_before(e)]
rescue NoMethodError
  p [:before_alias_kw, :no_method]
end

begin
  p [:before_sg_alias, call_sg_before(e)]
rescue NoMethodError
  p [:before_sg_alias, :no_method]
end

class Enumerator
  public :sz_before, :sz_kw_before, :sg_alias_before, :sz_after
end

p [:after_only, e.sz_after]
p [:pub_alias, e.sz_pub]

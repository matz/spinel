def set_w(x, v)
  x.w_alias = v
end

def set_a(x, v)
  x.a_alias = v
end

class Random
  attr_accessor :w
  attr :a, true
  private
  attr_writer :w
  attr :a, true
  public
  alias_method :w_alias=, :w=
  alias_method :a_alias=, :a=
end

r = [Random.new(1), 2][ARGV.size]

begin
  p [:before_w, set_w(r, 7)]
rescue NoMethodError
  p [:before_w, :no_method]
end

begin
  p [:before_a, set_a(r, 8)]
rescue NoMethodError
  p [:before_a, :no_method]
end

class Random
  public :w_alias=, :a_alias=
end

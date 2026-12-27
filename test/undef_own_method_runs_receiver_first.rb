# After an undef of a class's own method, the call still runs its receiver
# and its arguments before it raises NoMethodError. A receiver that can
# hold nil answers as nil does.
class UrfC
  def initialize(t); @t = t; puts "init #{t}"; end
  def f(a); a; end
  def y(x); yield x; end
  undef_method :to_s
  undef_method :inspect
  undef_method :f
end
class UrfC; undef_method :y; end

class UrfH
  def initialize(f); @x = UrfC.new(1) if f; end
  def s; @x.to_s; end
  def i; @x.inspect; end
  def g; @x.f((puts "arg"; 2)); end
end

begin; UrfC.new(0).to_s; rescue NoMethodError => e; puts e.message; end
begin; UrfC.new(0).y((puts "argument"; 1)) { |v| p v }; rescue NoMethodError => e; puts e.message; end
p UrfH.new(false).s
p UrfH.new(false).i
begin; UrfH.new(true).s; rescue NoMethodError => e; puts e.message; end
begin; UrfH.new(true).i; rescue NoMethodError => e; puts e.message; end
begin; UrfH.new(false).g; rescue NoMethodError => e; puts e.message; end
begin; UrfH.new(true).g; rescue NoMethodError => e; puts e.message; end
def urf_make; puts "make"; UrfC.new(2); end
begin; urf_make.f((puts "arg2"; 3)); rescue NoMethodError => e; puts e.message; end

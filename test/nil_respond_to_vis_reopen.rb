# NilClass visibility-only reopenings must be honored on nullable object,
# exception, and polymorphic receivers (private/protected hide builtins unless
# include_all is true; public exposes private Kernel builtins).

class NilClass
  private :public_method
  protected :inspect
  private :to_a
  public :puts
end

class BaseObj
  def base_only; 1; end
end

class SubObj < BaseObj
  undef_method :public_method
  undef_method :inspect
  def to_a; []; end
  def puts; :sub_puts; end
end

def check_typed(flag, inc)
  o = flag == 1 ? BaseObj.new : flag == 2 ? SubObj.new : nil
  p [
    o.respond_to?(:public_method),
    o.respond_to?(:public_method, true),
    o.respond_to?(:public_method, false),
    o.respond_to?(:public_method, inc),
    o.respond_to?(:inspect),
    o.respond_to?(:inspect, true),
    o.respond_to?(:to_a),
    o.respond_to?(:to_a, true),
    o.respond_to?(:puts),
    o.respond_to?(:puts, true),
    o.respond_to?(:equal?),
  ]
end

check_typed(1, false)
check_typed(2, false)
check_typed(0, false)
check_typed(0, true)

def check_poly(o, inc)
  p [
    o.respond_to?(:public_method),
    o.respond_to?(:public_method, true),
    o.respond_to?(:public_method, inc),
    o.respond_to?(:inspect),
    o.respond_to?(:inspect, true),
    o.respond_to?(:to_a),
    o.respond_to?(:to_a, true),
    o.respond_to?(:puts),
  ]
end

check_poly(BaseObj.new, false)
check_poly(SubObj.new, false)
check_poly(nil, false)
check_poly(nil, true)

class CustomErr < StandardError
  def public_method; :err; end
  def to_a; []; end
end

def check_exc(flag)
  e = flag == 1 ? CustomErr.new("boom") : flag == 2 ? StandardError.new("std") : nil
  p [
    e.respond_to?(:public_method),
    e.respond_to?(:public_method, true),
    e.respond_to?(:inspect),
    e.respond_to?(:inspect, true),
    e.respond_to?(:to_a),
    e.respond_to?(:to_a, true),
    e.respond_to?(:puts),
  ]
end

check_exc(1)
check_exc(2)
check_exc(0)

# A literal nil follows the same visibility words as a nullable receiver.
p [nil.respond_to?(:to_a), nil.respond_to?(:to_a, true), nil.respond_to?(:puts)]

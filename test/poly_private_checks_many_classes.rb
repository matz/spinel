# A boxed receiver's call, with one private method name in many classes: each
# site refuses the private and undefined ones, after the arguments have run.
class Base
  def sec(x) = "base #{x}"
end
class A < Base; private def sec(x) = "a #{x}"; end
class B < Base; private def sec(x) = "b #{x}"; end
class C < Base; private def sec(x) = "c #{x}"; end
class D < Base; private def sec(x) = "d #{x}"; end
class E < Base; private def sec(x) = "e #{x}"; end
class F < Base; private def sec(x) = "f #{x}"; end
class G < Base; private def sec(x) = "g #{x}"; end
class H < Base; private def sec(x) = "h #{x}"; end
class I < Base; undef sec; end
class J < Base; end

def arg(x)
  puts "arg #{x}"
  x
end

objs = [A.new, B.new, C.new, D.new, E.new, F.new, G.new, H.new, I.new, J.new, Base.new]
objs.each do |o|
  begin
    p o.sec(arg(1))
  rescue NoMethodError => e
    puts e.message, e.name, e.receiver.class
  end
end
objs.reverse_each do |o|
  begin
    p o.sec(arg(2))
  rescue NoMethodError => e
    puts e.message
  end
end

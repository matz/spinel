# An undef in a subclass stops the lookup for a receiver of several
# classes, for a direct call and for a send by a computed name: the
# subclass's instances raise NoMethodError, the superclass's answer.
class Base
  def bye = "base bye"
  def hi = "base hi"
end

class Sub < Base
  undef bye
end

class Sub2 < Base
  undef_method :hi
end

objs = [Base.new, Sub.new, Sub2.new]
objs.each do |o|
  begin
    puts o.bye
  rescue NoMethodError => e
    puts e.message
  end
  begin
    puts o.hi
  rescue NoMethodError => e
    puts e.message
  end
end
%w[bye hi].each do |m|
  objs.each do |o|
    begin
      puts o.send(m + "")
    rescue NoMethodError => e
      puts e.message
    end
  end
end

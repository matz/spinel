Base = BasicObject

class X < Base
  def hi
    :hi
  end
end

class Z < X
end

module M
  B = ::BasicObject
end

class Y < M::B
  def ok
    :ok
  end
end

C = Class.new(Base) do
  def dyn
    :dyn
  end
end

module Shadow
  class BasicObject
    def shadow_ok
      :shadow
    end
  end

  class Sub < BasicObject
  end
end

[X.new, Z.new, Y.new, C.new].each_with_index do |o, i|
  puts "#{i}: equal?=#{o.equal?(o)} obj=#{Object === o} basic=#{BasicObject === o}"
end

puts "superclasses: #{X.superclass}, #{Z.superclass}, #{Y.superclass}, #{C.superclass}"
p Y.ancestors

begin; X.new.to_s; puts "X.to_s ok"; rescue NoMethodError; puts "X.to_s NME"; end
begin; Z.new.frozen?; puts "Z.frozen? ok"; rescue NoMethodError; puts "Z.frozen? NME"; end
begin; Y.new.nil?; puts "Y.nil? ok"; rescue NoMethodError; puts "Y.nil? NME"; end
begin; C.new.object_id; puts "C.object_id ok"; rescue NoMethodError; puts "C.object_id NME"; end
begin; Y.new.class; puts "Y.class ok"; rescue NoMethodError; puts "Y.class NME"; end

s = Shadow::Sub.new
puts "shadow: #{s.shadow_ok} obj=#{Object === s} nil=#{s.nil?} frozen=#{s.frozen?}"
p [X.new.hi, Z.new.hi, Y.new.ok, C.new.dyn]
